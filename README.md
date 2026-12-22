# Intro

This is a toy project, made to learn terminal concepts in C. Development is stopped for an indefinite time.

This project is inspired by [Terminal Text Effects](https://github.com/ChrisBuilds/terminaltexteffects).

## Help

The build system for this project is CMake.
Setup build folders:
'''bash
cmake -B build
'''

Build project (same as 'make' when using Makefiles):
'''bash
cmake --build build
'''

## Known defects

| Area | Defect |
|---|---|
| Input | A lone Esc key is only reported when the next key arrives |
| Input | Extra mouse buttons (back, forward) are reported as left and middle clicks |
| Input | Turning input events off leaves mouse motion tracking on |
| Input | The resize event is lost when the event queue is full (buffers are still resized) |
| Boxes | `tau_put_box` draws `width + 1` by `height + 1` cells, `tau_put_box_grid` draws `width` by `height` |
| Boxes | In a grid, boxes that only touch are joined (`├┤` instead of `││`), and a box of width or height 2 joins with itself |
| Boxes | In a grid, a `TAU_BOX_NONE` box erases the borders of the boxes under it |
| Boxes | `tau_put_box` with a width or height of 0 draws outside of the box |
| Boxes | In a grid, a 1x1 box is not drawn, and a double box of width or height 1 loses its ends |
| Shapes | A rectangle with a negative x or y slides to the screen edge instead of being cut |
| Shapes | A rectangle cut by the screen edge gets a border on that edge |
| Shapes | Very flat ellipses lose their tips, and an ellipse with `ry = 0` is a single point |
| Shapes | A filled triangle with its 3 points on the same row is a single point |
| Text | `tau_put_str` breaks non-ASCII characters (`é` becomes 2 invalid symbols) |
| Text | `tau_put_str` with a negative x slides the text to the screen edge instead of cutting it |
| Text | Invalid codepoints (surrogates, above `0x10FFFF`) are sent as invalid UTF-8 |

## License

Licensed under either of [Apache License, Version 2.0](LICENSE-APACHE) or
[MIT license](LICENSE-MIT) at your option.

Unless you explicitly state otherwise, any contribution intentionally submitted
for inclusion in terminal-anim by you, as defined in the Apache-2.0 license, shall be
dual licensed as above, without any additional terms or conditions.
