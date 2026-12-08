# Testing on ApolloOS (V4SA, from the PC)

The V4SA's CF card boots CoffinOS (AmigaOS 3.x) or ApolloOS R9.5 through ApolloBoot. Both run the
same rshd/sshd with the same address and host key, so the remote shell works the same in both.
Measured with core 12846 and the R9.5 ROM (exec 51.3).

## Switching

```sh
export V4HOST=<the V4's address> V4BUSY="<your session name>"
tools/v4/apolloos.sh to-apollo   # about 1 minute; flags go back to CoffinOS right after arrival
...tests...
tools/v4/apolloos.sh to-coffin   # soft reboot (ApolloMap + Reboot), works even with a hung program
```

First full run (2026-12-07, OpenLara tests): to-apollo 1:08, to-coffin 41 s, both clean.

- Ask every other session that uses the V4 first (check `RAM:v4-busy`, and ask): their programs
  stop. Tell them when it is back in CoffinOS. The script writes `RAM:v4-busy` and leaves it; the
  reboot back to CoffinOS clears RAM, so write it again if you go on testing there.
- Because the boot flags are back on CoffinOS while you test, a freeze costs only a power cycle,
  which lands in CoffinOS. Power-cycle only when your own test froze the machine.
- Don't run ApolloFlash remotely (core or ROM): the user does that. A core flash also replaces
  the flashed ROM, so the ROM has to be flashed again after it.

## ApolloOS traps found so far

| Trap | What to do |
|---|---|
| `UnSetEnv` of an unset variable fails | `FailAt 21` at the top of scripts |
| Redirection must follow the command name | `prog >RAM:out args`, not `prog args >RAM:out` |
| `rdbread` cannot open scsi.device | read the boot flags from CoffinOS |
| Info shows DH1 (Programs:) with the wrong size after ApolloBoot mounts it | don't write to Programs: from ApolloOS; copy test programs to RAM: or use Games: |
| cybergraphics `BestCModeIDTags` returns INVALID_ID for 800x600x16 although the mode exists (fixed upstream after R9.5) | walk the modes with NextDisplayInfo / GetCyberIDAttr yourself |
| A process started with `NP_Input` set to a value that is not a file (libpthread does this) never frees its memory: AROS dos closes the input handle saved at process start | pass `NP_CloseInput, FALSE`; for libpthread see `compat/patches/aros-stuff-pthread-closeinput.patch` (upstream: AmigaPorts/aros-stuff#24) |
| Small Seek+Read is ~6x slower than CoffinOS; sequential reads are normal | read files in large blocks |
| `getenv()` (newlib) does not see `SetEnv` variables | use dos `GetVar` |
| lowlevel.library `ElapsedTime()` returns 0 (Kickstart 51.51), so a clock built on it stands still | timer.device `ReadEClock` |
| ahi.device units 0 and 3 fail to open (error -1) with the installed ENV:Sys/ahi.prefs; unit 1 works | try the other units, or let the user pick the unit |

## Tools that helped

- `smoke/allocspy.c` (build with the GCC 16 toolchain, run `allocspy SECONDS OUTFILE`): hooks
  AllocMem/AllocVec and lists which code holds memory, with the ROM module or segment. Found the
  thread leak in one 20-second run.
- `smoke/threadleak.c`: free memory after each thread or process start, in several start modes.
- Sample `Avail` every 10-20 s while a program runs: a steady fall that isn't loading is a leak.
- Run programs detached (`Run >NIL: <NIL: Execute script`) with their output and an `rc=$RC`
  line written to RAM:, and fetch the files; a freeze then keeps what was written.

## Results so far

OpenLara: five runs, all quit with rc=0, memory back within 500 KB, same frame rate as CoffinOS; 320x240 and 640x480 lookups work.

VCMI (v0.3.2):

New game, map, battle, music and sound effects all work. Menu 60 FPS, map 44 (CoffinOS 53),
battle 50 (CoffinOS 54); launch to menu 54 s (CoffinOS 42 s).
