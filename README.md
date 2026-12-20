# Intro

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

## TODO List
TODO: 
[] Make debug prints somewhere else than main drawing area
[] Resize screen adapt buffers
[] Add filled triangle api implem
[] Improve circle with ellipse
[] Fix fill circle (ugly)
[] Refactor reuse code in shapes (put_char)
[] Resize choose only one api call (polling)
[] Mouse detection event
[ ] Internal window support ? (with styles)
[ ] Special color anim support ? (with update function)
[ ] Animation system

## License

Licensed under either of [Apache License, Version 2.0](LICENSE-APACHE) or
[MIT license](LICENSE-MIT) at your option.

Unless you explicitly state otherwise, any contribution intentionally submitted
for inclusion in terminal-anim by you, as defined in the Apache-2.0 license, shall be
dual licensed as above, without any additional terms or conditions.
