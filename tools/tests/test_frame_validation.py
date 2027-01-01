# Copyright 2026 Tomas Mikalauskas
# SPDX-License-Identifier: Apache-2.0

import sys
from types import SimpleNamespace
from unittest.mock import Mock

import pytest

import ReplayKeraFrame as replay


@pytest.fixture
def images(monkeypatch):
    """Stand in for Qt images without requiring a GUI or a RenderDoc installation."""
    monkeypatch.delenv("KERA_UPDATE_REFERENCES", raising=False)
    actual = Mock()
    actual.isNull.return_value = False
    actual.width.return_value = 1280
    actual.height.return_value = 720
    scaled = actual.scaled.return_value
    scaled.width.return_value = 160
    scaled.height.return_value = 90
    scaled.size.return_value = (160, 90)
    expected = Mock()
    expected.size.return_value = (160, 90)
    diff = Mock()
    factory = Mock(side_effect=[actual, expected, diff])
    monkeypatch.setitem(sys.modules, "PySide2.QtGui", SimpleNamespace(QImage=factory))
    monkeypatch.setitem(sys.modules, "PySide2.QtCore", SimpleNamespace(Qt=Mock()))
    return actual, expected, diff


@pytest.mark.parametrize("changed", [0, 144, 145])
def test_one_percent_threshold(images, monkeypatch, tmp_path, changed):
    _, expected, diff = images
    monkeypatch.setattr(replay, "count_changed_pixels", lambda *_: changed)
    if changed <= 144:
        assert replay.compare_image("actual", "reference", tmp_path) == changed
        diff.save.assert_not_called()
    else:
        with pytest.raises(ValueError, match="145 pixels"):
            replay.compare_image("actual", "reference", tmp_path)
        expected.save.assert_called_once_with(str(tmp_path / "expected.png"))
        diff.save.assert_called_once_with(str(tmp_path / "difference.png"))


@pytest.mark.parametrize("invalid", ["actual", "extent", "reference"])
def test_invalid_images_fail(images, tmp_path, invalid):
    actual, expected, _ = images
    if invalid == "actual":
        actual.isNull.return_value = True
    elif invalid == "extent":
        actual.width.return_value = 640
    else:
        expected.size.return_value = (0, 0)
    with pytest.raises(ValueError):
        replay.compare_image("actual", "reference", tmp_path)


@pytest.mark.parametrize("ci", [False, True])
def test_reference_updates_are_local_only(images, monkeypatch, tmp_path, ci):
    monkeypatch.setenv("KERA_UPDATE_REFERENCES", "1")
    monkeypatch.delenv("GITHUB_ACTIONS", raising=False)
    reference = tmp_path / "refs" / "sample.png"
    save = images[0].scaled.return_value.save
    if ci:
        monkeypatch.setenv("CI", "true")
        with pytest.raises(ValueError, match="in CI"):
            replay.compare_image("actual", reference, tmp_path)
        save.assert_not_called()
    else:
        monkeypatch.delenv("CI", raising=False)
        assert replay.compare_image("actual", reference, tmp_path) == 0
        save.assert_called_once_with(str(reference))


def draw(event, colour, depth=0):
    return SimpleNamespace(flags=1, children=[], eventId=event, outputs=[colour], depthOut=depth, numInstances=1)


@pytest.fixture
def capture(monkeypatch, tmp_path):
    """Build a valid attachment frame that individual tests can deliberately break."""
    api = Mock()
    api.ActionFlags = SimpleNamespace(Drawcall=1, Present=2, Resolve=4)
    api.ResourceId.Null.return_value = 0
    api.ResultCode.Succeeded = 0

    file = api.OpenCaptureFile.return_value
    file.OpenFile.return_value = 0
    controller = Mock()
    file.OpenCapture.return_value = (0, controller)
    controller.SaveTexture.return_value = 0

    # Shadow depth 10, MSAA colour 20, resolved colour 30, then backbuffer 40.
    controller.GetRootActions.return_value = [
        draw(1, 0, 10),
        draw(2, 20, 11),
        SimpleNamespace(flags=4, children=[], eventId=3, copySource=20, copyDestination=30),
        draw(4, 40),
        SimpleNamespace(flags=2, children=[], eventId=5, copyDestination=40),
    ]
    controller.GetTextures.return_value = [
        SimpleNamespace(resourceId=20, msSamp=4),
        SimpleNamespace(resourceId=30, msSamp=1),
    ]
    controller.GetPipelineState.return_value.GetReadOnlyResources.return_value = [
        SimpleNamespace(descriptor=SimpleNamespace(resource=30))
    ]

    monkeypatch.setitem(sys.modules, "renderdoc", api)
    monkeypatch.setenv("KERA_REFERENCE_DIR", str(tmp_path))
    monkeypatch.setattr(replay, "compare_image", Mock(return_value=0))
    return file, controller


def test_resolved_frame_and_cleanup(capture, tmp_path):
    file, controller = capture
    result = replay.replay(tmp_path / "frame.rdc", 5)
    assert result == {"draws": 3, "inputs": 1, "changedPixels": 0}
    controller.SetFrameEvent.assert_called_once_with(4, True)
    assert controller.SaveTexture.call_args.args[0].resourceId == 40
    controller.Shutdown.assert_called_once()
    file.Shutdown.assert_called_once()


@pytest.mark.parametrize(
    ("index", "error"),
    [(1, "instanced"), (2, "scene colour"), (4, "Skybox"), (5, "resolved scene")],
)
def test_reject_invalid_sample_contracts(capture, tmp_path, index, error):
    file, controller = capture
    events = controller.GetRootActions.return_value
    events[2].copyDestination = 99
    if index == 4:
        events[1].outputs = [30]

    with pytest.raises(ValueError, match=error):
        replay.replay(tmp_path / "frame.rdc", index)
    controller.Shutdown.assert_called_once()
    file.Shutdown.assert_called_once()


@pytest.mark.parametrize("stage", ["file", "controller", "save"])
def test_replay_failure_releases_only_acquired_resources(capture, tmp_path, stage):
    file, controller = capture
    if stage == "file":
        file.OpenFile.return_value = 1
    elif stage == "controller":
        file.OpenCapture.return_value = (1, None)
    else:
        controller.SaveTexture.return_value = 1

    with pytest.raises(RuntimeError, match="1"):
        replay.replay(tmp_path / "frame.rdc", 5)
    assert controller.Shutdown.call_count == int(stage == "save")
    file.Shutdown.assert_called_once()
