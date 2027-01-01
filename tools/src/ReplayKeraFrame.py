# Copyright 2026 Tomas Mikalauskas
# SPDX-License-Identifier: Apache-2.0
"""Validate a captured frame in a dedicated qrenderdoc --python process.

RenderDoc supplies the replay and Qt bindings. Import them only where needed
so the image and event helpers can also run in the uv test environment.
"""

import json
import os
import traceback
from pathlib import Path

CHANNEL_TOLERANCE = 12
MAX_CHANGED_FRACTION = 0.01


def actions(roots):
    """Yield nested RenderDoc actions in capture order."""
    for action in roots:
        yield action
        yield from actions(action.children)


def rgb_error(actual, expected):
    """Return the largest RGB channel difference, ignoring alpha."""
    # Qt packs pixels as 0xAARRGGBB. Compare each byte before taking the maximum.
    red = abs(((actual >> 16) & 0xFF) - ((expected >> 16) & 0xFF))
    green = abs(((actual >> 8) & 0xFF) - ((expected >> 8) & 0xFF))
    blue = abs((actual & 0xFF) - (expected & 0xFF))

    return max(red, green, blue)


def count_changed_pixels(image, expected, diff):
    """Count pixels outside tolerance and fill the grayscale difference image."""
    changed = 0

    for y in range(image.height()):
        for x in range(image.width()):
            error = rgb_error(image.pixel(x, y), expected.pixel(x, y))
            if error > CHANNEL_TOLERANCE:
                changed += 1

            # Repeat the error in all three colour channels and keep the pixel opaque.
            diff.setPixel(x, y, 0xFF000000 | (error * 0x010101))

    return changed


def compare_image(actual, reference, output):
    """Compare a full-size capture with its reference or update the reference locally."""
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

    allowed_pixels = image.width() * image.height() * MAX_CHANGED_FRACTION
    if changed > allowed_pixels:
        expected.save(str(output / "expected.png"))
        diff.save(str(output / "difference.png"))
        raise ValueError(f"{changed} pixels exceed the RGB tolerance")

    return changed


def inspect_frame(controller, index, output):
    """Check the sample's rendering passes and compare the presented image."""
    import renderdoc as rd

    events = list(actions(controller.GetRootActions()))
    draws = [event for event in events if event.flags & rd.ActionFlags.Drawcall]
    presents = [event for event in events if event.flags & rd.ActionFlags.Present]

    if not draws or not presents or draws[-1].eventId >= presents[-1].eventId:
        raise ValueError("Expected a draw followed by presentation")

    final_draw = draws[-1]
    target = presents[-1].copyDestination
    if target == rd.ResourceId.Null() or target not in final_draw.outputs:
        raise ValueError("The final draw did not write the presented image")

    # Presentation has no draw pipeline. Inspect bindings at the last draw instead.
    controller.SetFrameEvent(final_draw.eventId, True)
    pipeline = controller.GetPipelineState()
    resources = pipeline.GetReadOnlyResources(rd.ShaderStage.Pixel)
    inputs = {binding.descriptor.resource for binding in resources}
    inputs.discard(rd.ResourceId.Null())

    if index == 1 and not any(draw.numInstances > 1 for draw in draws):
        raise ValueError("No instanced draw")

    if index in (2, 3, 4):
        check_scene_pass(draws, inputs, has_skybox=index == 4)

    if index == 5:
        check_attachment_passes(controller, events, draws, inputs)

    actual = output / "actual.png"
    save_target(controller, target, actual)

    reference = Path(os.environ["KERA_REFERENCE_DIR"]) / f"sample-{index}.png"
    changed = compare_image(actual, reference, output)
    return {"draws": len(draws), "inputs": len(inputs), "changedPixels": changed}


def check_scene_pass(draws, inputs, *, has_skybox):
    """Check the offscreen colour dependency in Many Lights and both helmet samples."""
    import renderdoc as rd

    # The IBL sample draws the skybox before the helmet in the same target.
    minimum_draws = 3 if has_skybox else 2
    if len(draws) < minimum_draws:
        raise ValueError("Missing scene or display draw")

    geometry = draws[-2]
    if geometry.depthOut == rd.ResourceId.Null() or geometry.outputs[0] not in inputs:
        raise ValueError("The final pass must sample the scene colour target produced with depth")

    if has_skybox and draws[0].outputs[0] != geometry.outputs[0]:
        raise ValueError("Skybox and helmet must share the scene colour target")


def check_attachment_passes(controller, events, draws, inputs):
    """Verify the shadow, multisampled scene, resolve and display passes in order."""
    import renderdoc as rd

    textures = {texture.resourceId: texture for texture in controller.GetTextures()}
    multisampled = {key for key, texture in textures.items() if texture.msSamp == 4}
    scene = [draw for draw in draws if draw.outputs[0] in multisampled]
    if not scene:
        raise ValueError("Missing 4x MSAA scene attachment")

    null = rd.ResourceId.Null()
    shadow_draws = [draw for draw in draws if draw.depthOut != null and draw.outputs[0] == null]
    if not shadow_draws or shadow_draws[0].eventId >= scene[0].eventId:
        raise ValueError("Missing depth-only shadow pass")

    # A resolve of an unrelated attachment must not satisfy the display dependency.
    for event in events:
        if not event.flags & rd.ActionFlags.Resolve:
            continue

        if not scene[-1].eventId < event.eventId < draws[-1].eventId:
            continue

        if event.copySource != scene[-1].outputs[0]:
            continue

        destination = event.copyDestination
        if destination in inputs and textures[destination].msSamp == 1:
            return

    raise ValueError("The final pass must sample the resolved scene colour")


def save_target(controller, target, actual):
    """Export the presented texture as a full-resolution PNG for diagnostics."""
    import renderdoc as rd

    save = rd.TextureSave()
    save.resourceId = target
    save.destType = rd.FileType.PNG
    result = controller.SaveTexture(save, str(actual))

    if result != rd.ResultCode.Succeeded:
        raise RuntimeError(str(result))


def replay(path, index):
    """Keep the capture open until its replay controller has shut down."""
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
    """Write the result or traceback for the PowerShell validation driver."""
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
