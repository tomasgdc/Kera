# Copyright 2026 Tomas Mikalauskas
# SPDX-License-Identifier: Apache-2.0
"""Run in a dedicated qrenderdoc --python process using its matching replay API."""

import json
import os
import traceback
from pathlib import Path


def actions(roots):
    for action in roots:
        yield action
        yield from actions(action.children)


def rgb_error(a, b):
    return max(abs(((a >> n) & 255) - ((b >> n) & 255)) for n in (0, 8, 16))


def count_changed_pixels(image, expected, diff):
    changed = 0
    for y in range(image.height()):
        for x in range(image.width()):
            error = rgb_error(image.pixel(x, y), expected.pixel(x, y))
            changed += error > 12
            diff.setPixel(x, y, 0xFF000000 | (error * 0x010101))
    return changed


def compare_image(actual, reference, output):
    from PySide2.QtCore import Qt
    from PySide2.QtGui import QImage

    image = QImage(str(actual))
    if image.isNull():
        raise ValueError("Could not read the presented image")
    if (image.width(), image.height()) != (1280, 720):
        raise ValueError("Expected a 1280 x 720 backbuffer")
    # Area averaging reduces sensitivity to subpixel rasterization differences.
    image = image.scaled(160, 90, Qt.IgnoreAspectRatio, Qt.SmoothTransformation)
    if os.environ.get("KERA_UPDATE_REFERENCES") == "1":
        if os.environ.get("CI") or os.environ.get("GITHUB_ACTIONS"):
            raise ValueError("Cannot update references in CI")
        reference.parent.mkdir(parents=True, exist_ok=True)
        if not image.save(str(reference)):
            raise IOError("Could not write reference")
        return 0

    expected = QImage(str(reference))
    if expected.size() != image.size():
        raise ValueError("Missing or invalid reference: " + str(reference))
    diff = QImage(image.size(), QImage.Format_RGB32)
    changed = count_changed_pixels(image, expected, diff)
    if changed > image.width() * image.height() * 0.01:
        expected.save(str(output / "expected.png"))
        diff.save(str(output / "difference.png"))
        raise ValueError(f"{changed} pixels exceed the RGB tolerance")
    return changed


def inspect_frame(controller, index, output):
    import renderdoc as rd

    events = list(actions(controller.GetRootActions()))
    draws = [a for a in events if a.flags & rd.ActionFlags.Drawcall]
    presents = [a for a in events if a.flags & rd.ActionFlags.Present]
    if not draws or not presents or draws[-1].eventId >= presents[-1].eventId:
        raise ValueError("Expected a draw followed by presentation")
    target = presents[-1].copyDestination
    if target == rd.ResourceId.Null() or target not in draws[-1].outputs:
        raise ValueError("The final draw did not write the presented image")
    controller.SetFrameEvent(draws[-1].eventId, True)
    pipe = controller.GetPipelineState()
    inputs = {r.descriptor.resource for r in pipe.GetReadOnlyResources(rd.ShaderStage.Pixel)}
    inputs.discard(rd.ResourceId.Null())
    if index == 1 and not any(a.numInstances > 1 for a in draws):
        raise ValueError("No instanced draw")
    if index in (2, 3, 4):
        if len(draws) < (3 if index == 4 else 2):
            raise ValueError("Missing scene or display draw")
        geometry = draws[-2]
        if geometry.depthOut == rd.ResourceId.Null() or geometry.outputs[0] not in inputs:
            raise ValueError("The final pass must sample the scene colour target produced with depth")
        if index == 4 and draws[0].outputs[0] != geometry.outputs[0]:
            raise ValueError("Skybox and helmet must share the scene colour target")
    if index == 5:
        textures = {t.resourceId: t for t in controller.GetTextures()}
        scene = [a for a in draws if a.outputs[0] in textures and textures[a.outputs[0]].msSamp == 4]
        if not scene:
            raise ValueError("Missing 4x MSAA scene attachment")
        if not any(
            a.depthOut != rd.ResourceId.Null() and a.outputs[0] == rd.ResourceId.Null() and a.eventId < scene[0].eventId
            for a in draws
        ):
            raise ValueError("Missing depth-only shadow pass")
        if not any(
            a.flags & rd.ActionFlags.Resolve
            and scene[-1].eventId < a.eventId < draws[-1].eventId
            and a.copySource == scene[-1].outputs[0]
            and a.copyDestination in inputs
            and textures[a.copyDestination].msSamp == 1
            for a in events
        ):
            raise ValueError("The final pass must sample the resolved scene colour")

    save = rd.TextureSave()
    save.resourceId = target
    save.destType = rd.FileType.PNG
    actual = output / "actual.png"
    result = controller.SaveTexture(save, str(actual))
    if result != rd.ResultCode.Succeeded:
        raise RuntimeError(str(result))
    reference = Path(os.environ["KERA_REFERENCE_DIR"]) / f"sample-{index}.png"
    changed = compare_image(actual, reference, output)
    return {"draws": len(draws), "inputs": len(inputs), "changedPixels": changed}


def replay(path, index):
    import renderdoc as rd

    capture = rd.OpenCaptureFile()
    try:
        status = capture.OpenFile(str(path), "", None)
        if status != rd.ResultCode.Succeeded:
            raise RuntimeError(str(status))
        status, controller = capture.OpenCapture(rd.ReplayOptions(), None)
        if status != rd.ResultCode.Succeeded:
            raise RuntimeError(str(status))
        try:
            return inspect_frame(controller, index, path.parent)
        finally:
            controller.Shutdown()
    finally:
        capture.Shutdown()


def main():
    path = Path(os.environ["KERA_CAPTURE_PATH"])
    try:
        result = replay(path, int(os.environ["KERA_SAMPLE_INDEX"]))
    except Exception:
        result = {"error": traceback.format_exc()}
    (path.parent / "replay.json").write_text(json.dumps(result, indent=2))
    # This process exists only for this replay; never enter the interactive UI.
    os._exit(int("error" in result))


if __name__ == "__main__":
    main()
