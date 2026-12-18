#include <string.h>
#include <strings.h>

#include "chprintf.h"
#include "ff.h"
#include "fatfs_shell.h"
#include "ramfs.h"

bool fatfs_shell_path(BaseSequentialStream *chp, const char *name,
                      char *path, bool nand_mounted) {
  const char *p, *part;
  bool nand;
  size_t len;

  if (strncmp(name, "ram:", 4U) == 0) {
    p = name + 4;
    nand = false;
  }
  else if (strncmp(name, "nand:", 5U) == 0) {
    p = name + 5;
    nand = true;
  }
  else {
    chprintf(chp, "path requires ram: or nand: prefix\r\n");
    return false;
  }
  while (*p == '/') p++;
  len = strlen(p);
  if (len + 4U > FATFS_SHELL_PATH_MAX || strchr(p, ':') != NULL ||
      strchr(p, '\\') != NULL) {
    chprintf(chp, "invalid or too long path: %s\r\n", name);
    return false;
  }
  part = p;
  while (*part != '\0') {
    const char *end = strchr(part, '/');
    size_t n = end != NULL ? (size_t)(end - part) : strlen(part);
    if (n == 0U || n > FF_MAX_LFN || part[n - 1U] == '.' ||
        part[n - 1U] == ' ' ||
        (!nand && part == p && n == 8U &&
         strncasecmp(part, "TFTP.TMP", n) == 0)) {
      chprintf(chp, "invalid or reserved path: %s\r\n", name);
      return false;
    }
    if (end == NULL) break;
    part = end + 1;
  }
  if (nand && !nand_mounted) {
    chprintf(chp, "NAND not mounted; use dhara mount\r\n");
    return false;
  }
  if (!nand && !ramfs_ensure(chp)) return false;
  path[0] = nand ? '1' : '0';
  path[1] = ':';
  path[2] = '/';
  memcpy(path + 3, p, len + 1U);
  return true;
}

static void copy_file(BaseSequentialStream *chp, char *src, char *dst,
                      bool force) {
  struct copy_state {
    FIL in, out;
    FILINFO info;
    unsigned char buffer[512];
  } *s = chHeapAlloc(NULL, sizeof(*s));
  FRESULT fr, close_fr;
  UINT n, written;
  bool output_open = false;

  if (s == NULL) {
    chprintf(chp, "cp: out of memory\r\n");
    return;
  }
  if (dst[3] == '\0') {
    fr = FR_OK;
    s->info.fattrib = AM_DIR;
  }
  else fr = f_stat(dst, &s->info);
  if (fr == FR_OK && (s->info.fattrib & AM_DIR) != 0U) {
    const char *base = strrchr(src, '/');
    size_t dlen = strlen(dst), blen;
    base = base != NULL ? base + 1 : src;
    blen = strlen(base);
    if (blen == 0U || dlen + 1U + blen + 1U > FATFS_SHELL_PATH_MAX) {
      chprintf(chp, "cp: invalid destination path\r\n");
      chHeapFree(s);
      return;
    }
    if (dlen != 0U && dst[dlen - 1U] != '/') dst[dlen++] = '/';
    memcpy(dst + dlen, base, blen + 1U);
    if (strcasecmp(dst, "0:/TFTP.TMP") == 0) {
      chprintf(chp, "cp: reserved destination\r\n");
      chHeapFree(s);
      return;
    }
  }
  else if (fr != FR_OK && fr != FR_NO_FILE) {
    chprintf(chp, "cp: destination lookup failed: %d\r\n", (int)fr);
    chHeapFree(s);
    return;
  }
  fr = f_open(&s->in, src, FA_READ);
  if (fr != FR_OK) {
    chprintf(chp, "cp: source open failed: %d\r\n", (int)fr);
    chHeapFree(s);
    return;
  }
  fr = f_open(&s->out, dst, FA_WRITE |
              (force ? FA_CREATE_ALWAYS : FA_CREATE_NEW));
  if (fr == FR_OK) {
    output_open = true;
    do {
      fr = f_read(&s->in, s->buffer, sizeof(s->buffer), &n);
      if (fr != FR_OK || n == 0U) break;
      fr = f_write(&s->out, s->buffer, n, &written);
      if (fr == FR_OK && written != n) fr = FR_DISK_ERR;
    } while (fr == FR_OK);
  }
  if (output_open) {
    close_fr = f_close(&s->out);
    if (fr == FR_OK) fr = close_fr;
    else if (close_fr != FR_OK)
      chprintf(chp, "cp: destination close failed: %d\r\n", (int)close_fr);
  }
  close_fr = f_close(&s->in);
  if (fr == FR_OK) fr = close_fr;
  else if (close_fr != FR_OK)
    chprintf(chp, "cp: source close failed: %d\r\n", (int)close_fr);
  if (fr != FR_OK) chprintf(chp, "cp failed: %d\r\n", (int)fr);
  chHeapFree(s);
}

void fatfs_shell_command(BaseSequentialStream *chp, const char *command,
                         int argc, char *argv[], bool nand_mounted) {
  char path[FATFS_SHELL_PATH_MAX], dst[FATFS_SHELL_PATH_MAX];
  bool force = false;
  FRESULT fr;

  if (strcmp(command, "cp") == 0 && argc == 3 &&
      strcmp(argv[0], "-f") == 0) {
    force = true;
    argc--;
    argv++;
  }
  if ((strcmp(command, "cp") == 0 || strcmp(command, "mv") == 0) ?
      argc != 2 : (strcmp(command, "ls") == 0 ? argc > 1 : argc != 1)) {
    chprintf(chp, "usage: %s %s\r\n", command,
             strcmp(command, "cp") == 0 ? "[-f] <source> <destination>" :
             strcmp(command, "mv") == 0 ? "<source> <destination>" :
             strcmp(command, "ls") == 0 ? "[ram:|nand:<path>]" :
             "<ram:|nand:path>");
    return;
  }
  if (!fatfs_shell_path(chp, argc == 0 ? "ram:" : argv[0],
                        path, nand_mounted)) return;
  if (strcmp(command, "cp") == 0 || strcmp(command, "mv") == 0) {
    if (!fatfs_shell_path(chp, argv[1], dst, nand_mounted)) return;
    if (strcmp(command, "cp") == 0) copy_file(chp, path, dst, force);
    else if (path[0] != dst[0])
      chprintf(chp, "mv: cross-volume move unsupported; use cp then rm\r\n");
    else {
      fr = f_rename(path, dst);
      if (fr != FR_OK) chprintf(chp, "mv failed: %d\r\n", (int)fr);
    }
    return;
  }
  if (strcmp(command, "ls") == 0) {
    DIR dir;
    FILINFO info;
    if (path[3] != '\0') {
      fr = f_stat(path, &info);
      if (fr != FR_OK) {
        chprintf(chp, "ls failed: %d\r\n", (int)fr);
        return;
      }
      if ((info.fattrib & AM_DIR) == 0U) {
        chprintf(chp, "%s  %lu bytes\r\n", info.fname,
                 (unsigned long)info.fsize);
        return;
      }
    }
    fr = f_opendir(&dir, path);
    if (fr == FR_OK) {
      while ((fr = f_readdir(&dir, &info)) == FR_OK && info.fname[0] != '\0')
        chprintf(chp, "%s%s  %lu bytes\r\n", info.fname,
                 (info.fattrib & AM_DIR) ? "/" : "",
                 (unsigned long)info.fsize);
      FRESULT close_fr = f_closedir(&dir);
      if (fr == FR_OK) fr = close_fr;
      else if (close_fr != FR_OK)
        chprintf(chp, "ls: close failed: %d\r\n", (int)close_fr);
    }
  }
  else if (strcmp(command, "mkdir") == 0) fr = f_mkdir(path);
  else if (strcmp(command, "rm") == 0 || strcmp(command, "rmdir") == 0) {
    FILINFO info;
    if (path[3] == '\0') {
      chprintf(chp, "%s: cannot remove volume root\r\n", command);
      return;
    }
    fr = f_stat(path, &info);
    if (fr == FR_OK && ((info.fattrib & AM_DIR) != 0U) !=
        (strcmp(command, "rmdir") == 0)) {
      chprintf(chp, "%s: wrong object type\r\n", command);
      return;
    }
    if (fr == FR_OK) fr = f_unlink(path);
  }
  else if (strcmp(command, "cat") == 0) {
    FIL *file = chHeapAlloc(NULL, sizeof(*file));
    unsigned char buffer[256];
    UINT n;
    if (file == NULL) {
      chprintf(chp, "cat: out of memory\r\n");
      return;
    }
    fr = f_open(file, path, FA_READ);
    if (fr == FR_OK) {
      do {
        fr = f_read(file, buffer, sizeof(buffer), &n);
        if (fr == FR_OK && n != 0U && streamWrite(chp, buffer, n) != n) {
          chprintf(chp, "cat: output failed\r\n");
          fr = FR_DISK_ERR;
        }
      } while (fr == FR_OK && n != 0U);
      FRESULT close_fr = f_close(file);
      if (fr == FR_OK) fr = close_fr;
      else if (close_fr != FR_OK)
        chprintf(chp, "cat: close failed: %d\r\n", (int)close_fr);
    }
    chHeapFree(file);
  }
  else {
    chprintf(chp, "unknown filesystem command: %s\r\n", command);
    return;
  }
  if (fr != FR_OK) chprintf(chp, "%s failed: %d\r\n", command, (int)fr);
}
