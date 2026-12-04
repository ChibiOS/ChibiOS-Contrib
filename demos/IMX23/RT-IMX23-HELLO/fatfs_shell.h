#ifndef FATFS_SHELL_H
#define FATFS_SHELL_H

#include "hal.h"

#define FATFS_SHELL_PATH_MAX 512U

bool fatfs_shell_path(BaseSequentialStream *chp, const char *name,
                      char *path, bool nand_mounted);
void fatfs_shell_command(BaseSequentialStream *chp, const char *command,
                         int argc, char *argv[], bool nand_mounted);

#endif
