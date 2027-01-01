# Copyright 2026 Tomas Mikalauskas
# SPDX-License-Identifier: Apache-2.0

from types import SimpleNamespace
from unittest.mock import Mock, call

import pytest

from ReplayKeraFrame import actions, count_changed_pixels, rgb_error


@pytest.mark.parametrize(
    ("actual", "expected", "error"),
    [
        (0x00112233, 0xFF112233, 0),
        (0xFF0000, 0x000000, 255),
        (0x000000, 0x00FF00, 255),
        (0x010203, 0x010217, 20),
        (0x102030, 0x203040, 16),
    ],
)
def test_rgb_error_uses_largest_channel_difference_and_ignores_alpha(actual, expected, error):
    assert rgb_error(actual, expected) == error


def test_tolerance_is_inclusive_and_diff_preserves_pixel_positions():
    image = Mock()
    image.width.return_value = 2
    image.height.return_value = 1
    image.pixel.side_effect = [0x0C0000, 0x00000D]
    expected = Mock()
    expected.pixel.return_value = 0
    diff = Mock()

    assert count_changed_pixels(image, expected, diff) == 1
    assert diff.setPixel.call_args_list == [call(0, 0, 0xFF0C0C0C), call(1, 0, 0xFF0D0D0D)]


def test_nested_render_passes_keep_event_order():
    draw = SimpleNamespace(children=[])
    scene = SimpleNamespace(children=[draw])
    submit = SimpleNamespace(children=[scene])
    present = SimpleNamespace(children=[])

    assert list(actions([submit, present])) == [submit, scene, draw, present]
