ChibiOS-Contrib
===============

![test build](https://github.com/ChibiOS/ChibiOS-Contrib/workflows/build%20tests/badge.svg)
[![Join the chat at https://gitter.im/ChibiOS/contrib](https://badges.gitter.im/ChibiOS/contrib.svg)](https://gitter.im/ChibiOS/contrib?utm_source=badge&utm_medium=badge&utm_campaign=pr-badge&utm_content=badge)

Community ports, drivers, boards and demos for [ChibiOS](https://www.chibios.org).
This code is not part of the core ChibiOS project, copyright is retained by the
original authors. See the notes in the file headers.

#### Using

The `chibios-21.11.x` branch works with the ChibiOS `stable_21.11.x` branch.

The makefiles expect ChibiOS in a `ChibiOS` folder next to this repository. Set `CHIBIOS`
to use another location:

```
cd ChibiOS-Contrib/testhal/STM32/STM32F3xx/TIMCAP
make CHIBIOS=~/src/ChibiOS
```

Both can be added to a project as submodules:

```
git submodule add https://github.com/ChibiOS/ChibiOS.git
git submodule add https://github.com/ChibiOS/ChibiOS-Contrib.git
```

Some demos need archives from `ext`, extract them in place with `7z x`. The MIMXRT ports
need the NXP SDK: `git submodule update --init ext/mcux-sdk`.

#### Layout

- `os/hal/ports`: MCU ports
- `os/hal/boards`: board files
- `os/various`: libraries and device drivers
- `demos`, `testhal`: examples and driver tests
- `tools`: scripts, see below

#### Tools

- `chbuild.sh PATH...`: builds every project under the given paths. Set `CH_PATH` for the ChibiOS location.
- `upgrade.py -c CHIBIOS -p PROJECT`: updates `chconf.h`, `halconf.h` and STM32 `mcuconf.h` files, keeping their settings.
- `mx2board.py`: creates board GPIO definitions from an STM32CubeMX project.
- `mx2conf.py`: updates `halconf.h` and `mcuconf.h` from an STM32CubeMX project.

#### Contributing

- Open pull requests against `chibios-21.11.x`.
- Build the projects of the ports you change with `tools/chbuild.sh`. CI does the same with GCC 15.
- Follow the [style guide](https://www.chibios.org/dokuwiki/doku.php?id=chibios:guides:style_guide).
- Feel free to add your name to `AUTHORS.txt`.

Questions can be asked on the [forum](https://forum.chibios.org).
