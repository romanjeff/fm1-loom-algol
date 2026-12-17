# The open compiler (pi32v2 LLVM)

The firmware is built with pi32v2-llvm **23.1.6-2** from <https://github.com/jvitkauskas/pi32v2-llvm> (release
`pi32v2-23.1.6-2`, file `pi32v2-llvm-23.1.6-2-linux-x64.tar.xz`, sha256
`b9aa6878a3e9863d54f7dea96ec5dd2e4f438b02a1503f7b042fa601bb5e4c22`). Unpack it and point `FM1B_OPEN_TC` at its `bin/`, or
put it at `~/.pi32v2-llvm/current`. A release refuses another version, because it gives another image.

`base/tools/build.py` writes an LLVM package only when three checks pass:

1. **The 64-bit multiply rule.** This chip can return a wrong result for a 64-bit multiply when certain memory reads are
   close to it. The build looks at the finished code and stops on a risky place. `builds/llvm_near32.txt` lists the places
   that were looked at and accepted.
2. **The update loader** is built with JieLi's compiler, and must be identical to the one from a full JieLi build of the
   same source (`FM1B_LOADER_TWIN`).
3. **The clock check** (`tests/host/cpu396_ir_check.py`): the 396 MHz clock is raised only on units whose flash chip is the
   tested one.

`llvm_final_os` and `final_os` in a build file name the source files built for size.
