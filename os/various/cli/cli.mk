#
#    ChibiOS - Copyright (C) 2026 Xael South.
#
#    Licensed under the Apache License, Version 2.0 (the "License");
#    you may not use this file except in compliance with the License.
#    You may obtain a copy of the License at
#
#        http://www.apache.org/licenses/LICENSE-2.0
#
#    Unless required by applicable law or agreed to in writing, software
#    distributed under the License is distributed on an "AS IS" BASIS,
#    WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
#    See the License for the specific language governing permissions and
#    limitations under the License.
#

# CLI (command line interface) modules: xshell/shell command collections.
#   clock_cmds.c - generic "clocks"/"clock" xshell commands (needs a port
#                  with CLK_ARRAY_SIZE/CLK_POINT_NAMES; compiles to nothing
#                  otherwise). Requires xshell.
#   devmem.c     - Linux-style "devmem" physical memory read/write command.
#   net_shell.c, syslog.c, telnetd.c and sio_sio.c are optional lwIP modules.
#   tftpd_lfs.c additionally requires the lwIP TFTP app and LittleFS.
#   Add these explicitly when their dependencies are configured.

CLISRC = $(CHIBIOS_CONTRIB)/os/various/cli/cli.c \
         $(CHIBIOS_CONTRIB)/os/various/cli/clock_cmds.c \
         $(CHIBIOS_CONTRIB)/os/various/cli/devmem.c
CLIINC = $(CHIBIOS_CONTRIB)/os/various/cli

# Shared variables
ALLCSRC += $(CLISRC)
ALLINC  += $(CLIINC)
