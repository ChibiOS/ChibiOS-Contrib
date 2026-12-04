/*
    ChibiOS - Copyright (C) 2026 Xael South.

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0

    Unless required by applicable law or agreed to in writing, software
    distributed under the License is distributed on an "AS IS" BASIS,
    WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
    See the License for the specific language governing permissions and
    limitations under the License.
*/

#include "ch.h"
#include "hal.h"
#include "board.h"
#include "ramfs.h"

#if defined(BOARD_IMX23_EVK) && defined(BOARD_ENC28J60) && IMX23_HELLO_SHELL_ONLY

#include <string.h>
#include <strings.h>

#include "chprintf.h"
#include "ff.h"
#include "lwip/api.h"
#include "mbedtls/sha256.h"
#include "ramdisk.h"
#include "settings.h"

#define RAMDISK_SECTOR_SIZE 512U
#define RAMDISK_SECTOR_COUNT 32768U
#define TFTP_BLOCK_SIZE 512U
#define TFTP_TIMEOUT_MS 5000U
#define TFTP_RETRIES 5U
#define TFTP_TEMP_NAME "TFTP.TMP"

static uint8_t ramfs_storage[RAMDISK_SECTOR_SIZE * RAMDISK_SECTOR_COUNT];
static uint8_t format_buffer[4096];
RamDisk ramfs_disk;
static FATFS ramfs;
static bool ramfs_mounted;

static bool ramfs_ready(BaseSequentialStream *chp) {
  static const MKFS_PARM options = { FM_FAT | FM_SFD, 1U, 0U, 0U, 0U };
  FRESULT rc;

  if (ramfs_mounted) {
    return true;
  }
  ramdiskObjectInit(&ramfs_disk);
  ramdiskStart(&ramfs_disk, ramfs_storage, RAMDISK_SECTOR_SIZE,
               RAMDISK_SECTOR_COUNT, false);
  rc = f_mkfs("0:", &options, format_buffer, sizeof(format_buffer));
  if (rc == FR_OK) {
    rc = f_mount(&ramfs, "0:", 1U);
  }
  if (rc != FR_OK) {
    chprintf(chp, "RAM filesystem initialization failed: %d\r\n", (int)rc);
    return false;
  }
  ramfs_mounted = true;
  chprintf(chp, "RAM filesystem initialized (16 MiB, lost on reset)\r\n");
  return true;
}

bool ramfs_ensure(BaseSequentialStream *chp) {
  return ramfs_ready(chp);
}

static bool ramfs_name_valid(const char *name) {
  return name[0] != '\0' && strcmp(name, ".") != 0 &&
         strcmp(name, "..") != 0 && strcasecmp(name, TFTP_TEMP_NAME) != 0 &&
         strchr(name, '/') == NULL && strchr(name, '\\') == NULL &&
         strchr(name, ':') == NULL && strlen(name) <= FF_MAX_LFN;
}

static void file_sha256(BaseSequentialStream *chp, const char *path,
                        const char *display_name, bool standard_output) {
  struct sha256_state {
    FIL file;
    mbedtls_sha256_context sha;
    uint8_t buffer[512], digest[32];
  } *state;
  const char *command = standard_output ? "sha256sum" : "ramfs";
  FRESULT read_rc = FR_OK, close_rc;
  int rc;
  UINT count;

  state = chHeapAlloc(NULL, sizeof(*state));
  if (state == NULL) {
    chprintf(chp, "%s: out of memory\r\n", command);
    return;
  }
  read_rc = f_open(&state->file, path, FA_READ);
  if (read_rc != FR_OK) {
    chprintf(chp, "%s: open %s failed: %d\r\n", command, display_name,
             (int)read_rc);
    chHeapFree(state);
    return;
  }
  mbedtls_sha256_init(&state->sha);
  rc = mbedtls_sha256_starts(&state->sha, 0);
  while (rc == 0) {
    read_rc = f_read(&state->file, state->buffer, sizeof(state->buffer), &count);
    if (read_rc != FR_OK || count == 0U) break;
    rc = mbedtls_sha256_update(&state->sha, state->buffer, count);
  }
  if (rc == 0 && read_rc == FR_OK) {
    rc = mbedtls_sha256_finish(&state->sha, state->digest);
  }
  mbedtls_sha256_free(&state->sha);
  close_rc = f_close(&state->file);
  if (rc != 0 || read_rc != FR_OK || close_rc != FR_OK) {
    chprintf(chp, "%s: sha256 failed: %d (read %d, close %d)\r\n",
             command, rc, (int)read_rc, (int)close_rc);
  }
  else {
    if (!standard_output) chprintf(chp, "SHA256 ");
    for (unsigned i = 0U; i < sizeof(state->digest); i++) {
      chprintf(chp, "%02x", (unsigned)state->digest[i]);
    }
    chprintf(chp, "  %s\r\n", display_name);
  }
  chHeapFree(state);
}

static void ramfs_sha256(BaseSequentialStream *chp, const char *name) {
  char path[FF_MAX_LFN + 4U];
  if (!ramfs_name_valid(name) || !ramfs_ready(chp)) return;
  memcpy(path, "0:/", 3U);
  strcpy(path + 3, name);
  file_sha256(chp, path, name, false);
}

void ramfs_sha256sum(BaseSequentialStream *chp, const char *path,
                     const char *display_name) {
  file_sha256(chp, path, display_name, true);
}

static FIL reader_file;
static bool reader_open;

bool ramfs_file_open(BaseSequentialStream *chp, const char *name,
                     uint32_t *size) {
  FRESULT fr;

  if (!ramfs_ready(chp) || reader_open) {
    return false;
  }
  fr = f_open(&reader_file, name, FA_READ);
  if (fr != FR_OK) {
    chprintf(chp, "ramfs: open %s failed: %d\r\n", name, (int)fr);
    return false;
  }
  reader_open = true;
  *size = (uint32_t)f_size(&reader_file);
  return true;
}

int ramfs_file_read(void *ctx, uint32_t offset, uint8_t *buf, uint32_t len) {
  UINT n;

  (void)ctx;
  if (!reader_open || f_lseek(&reader_file, offset) != FR_OK ||
      f_read(&reader_file, buf, len, &n) != FR_OK || n != len) {
    return -1;
  }
  return 0;
}

void ramfs_file_close(void) {

  if (reader_open) {
    (void)f_close(&reader_file);
    reader_open = false;
  }
}

void ramfs_cmd(BaseSequentialStream *chp, int argc, char *argv[]) {
  FRESULT rc;

  if (argc < 1 || !ramfs_ready(chp)) {
    if (argc < 1) {
      chprintf(chp, "usage: ramfs ls|sha256 <file>|rm <file>\r\n");
    }
    return;
  }
  if (argc == 1 && strcmp(argv[0], "ls") == 0) {
    DIR dir;
    FILINFO info;

    rc = f_opendir(&dir, "0:/");
    if (rc != FR_OK) {
      chprintf(chp, "ramfs: ls failed: %d\r\n", (int)rc);
      return;
    }
    while ((rc = f_readdir(&dir, &info)) == FR_OK && info.fname[0] != '\0') {
      chprintf(chp, "%s %lu bytes%s\r\n", info.fname, (unsigned long)info.fsize,
               (info.fattrib & AM_DIR) ? " (dir)" : "");
    }
    if (rc != FR_OK) {
      chprintf(chp, "ramfs: directory read failed: %d\r\n", (int)rc);
    }
    rc = f_closedir(&dir);
    if (rc != FR_OK) {
      chprintf(chp, "ramfs: directory close failed: %d\r\n", (int)rc);
    }
  }
  else if (argc == 2 && ramfs_name_valid(argv[1]) &&
           strcmp(argv[0], "sha256") == 0) {
    ramfs_sha256(chp, argv[1]);
  }
  else if (argc == 2 && ramfs_name_valid(argv[1]) &&
           strcmp(argv[0], "rm") == 0) {
    rc = f_unlink(argv[1]);
    chprintf(chp, "ramfs: remove %s: %d\r\n", argv[1], (int)rc);
  }
  else {
    chprintf(chp, "usage: ramfs ls|sha256 <file>|rm <file>\r\n");
  }
}

static err_t tftp_send(struct netconn *conn, const ip_addr_t *addr, u16_t port,
                       const void *data, u16_t len) {
  struct netbuf *buf = netbuf_new();
  err_t err;

  if (buf == NULL) {
    return ERR_MEM;
  }
  err = netbuf_ref(buf, data, len);
  if (err == ERR_OK) {
    err = netconn_sendto(conn, buf, addr, port);
  }
  netbuf_delete(buf);
  return err;
}

static void tftp_dally(BaseSequentialStream *chp, struct netconn *conn,
                       const ip_addr_t *address, u16_t port, const uint8_t ack[4]) {
  systime_t start = chVTGetSystemTimeX();

  netconn_set_recvtimeout(conn, 1000U);
  while (chVTTimeElapsedSinceX(start) < TIME_MS2I(TFTP_TIMEOUT_MS + 1000U)) {
    struct netbuf *packet = NULL;
    uint8_t header[4];
    err_t err = netconn_recv(conn, &packet);

    if (err == ERR_TIMEOUT) {
      continue;
    }
    if (err != ERR_OK) {
      chprintf(chp, "tftp: final ACK wait failed: %d (file saved)\r\n", (int)err);
      return;
    }
    if (ip_addr_cmp(netbuf_fromaddr(packet), address) &&
        netbuf_fromport(packet) == port && netbuf_len(packet) >= sizeof(header) &&
        netbuf_copy(packet, header, sizeof(header)) == sizeof(header) &&
        header[0] == 0U && header[1] == 3U &&
        header[2] == ack[2] && header[3] == ack[3]) {
      err = tftp_send(conn, address, port, ack, 4U);
      if (err != ERR_OK) {
        chprintf(chp, "tftp: final ACK retry failed: %d (file saved)\r\n", (int)err);
      }
    }
    netbuf_delete(packet);
  }
}

void ramfs_cmd_tftp(BaseSequentialStream *chp, int argc, char *argv[]) {
  imx23_settings_t s;
  char server_text[IP4ADDR_STRLEN_MAX];
  const char *server;
  const char *name;
  ip_addr_t address;
  struct netconn *conn = NULL;
  struct netbuf *packet = NULL;
  FIL *file;
  FILINFO info;
  uint8_t buf[TFTP_BLOCK_SIZE + 5U], request[FF_MAX_LFN + 9U], ack[4];
  u16_t request_len, port = 69U, expected = 1U;
  unsigned retries = 0U;
  uint32_t total = 0U;
  bool opened = false, committed = false, peer_set = false;
  err_t err;
  FRESULT rc;

  imx23_settings_snapshot(&s);
  server = ip4addr_ntoa_r(&s.tftp_server, server_text, sizeof(server_text));
  if (argc == 2 && strcmp(argv[0], "get") == 0) {
    name = argv[1];
  }
  else if (argc == 3 && strcmp(argv[0], "get") == 0) {
    server = argv[1];
    name = argv[2];
  }
  else {
    chprintf(chp, "usage: tftp get [server-ip] <file>\r\n");
    return;
  }
  if (!ramfs_name_valid(name) || !ipaddr_aton(server, &address)) {
    chprintf(chp, "tftp: invalid server address or file name\r\n");
    return;
  }
  if (!ramfs_ready(chp)) {
    return;
  }
  rc = f_stat(name, &info);
  if (rc == FR_OK) {
    chprintf(chp, "tftp: %s already exists; remove it first\r\n", name);
    return;
  }
  if (rc != FR_NO_FILE) {
    chprintf(chp, "tftp: cannot inspect destination: %d\r\n", (int)rc);
    return;
  }
  file = chHeapAlloc(NULL, sizeof(*file));
  if (file == NULL) {
    chprintf(chp, "tftp: out of memory\r\n");
    return;
  }
  rc = f_open(file, TFTP_TEMP_NAME, FA_WRITE | FA_CREATE_ALWAYS);
  if (rc != FR_OK) {
    chprintf(chp, "tftp: cannot create temporary file: %d\r\n", (int)rc);
    chHeapFree(file);
    return;
  }
  opened = true;
  conn = netconn_new(NETCONN_UDP);
  if (conn == NULL) {
    chprintf(chp, "tftp: UDP allocation failed\r\n");
    goto done;
  }
  netconn_set_recvtimeout(conn, TFTP_TIMEOUT_MS);
  err = netconn_bind(conn, IP_ADDR_ANY, 0);
  if (err != ERR_OK) {
    chprintf(chp, "tftp: UDP bind failed: %d\r\n", (int)err);
    goto done;
  }
  request[0] = 0U;
  request[1] = 1U;
  request_len = (u16_t)strlen(name);
  memcpy(&request[2], name, request_len + 1U);
  memcpy(&request[3U + request_len], "octet", 6U);
  request_len += 9U;
  err = tftp_send(conn, &address, port, request, request_len);
  if (err != ERR_OK) {
    chprintf(chp, "tftp: request failed: %d\r\n", (int)err);
    goto done;
  }
  chprintf(chp, "Downloading %s from %s to RAM...\r\n", name, server);
  for (;;) {
    u16_t len, opcode, block;

    err = netconn_recv(conn, &packet);
    if (err == ERR_TIMEOUT) {
      if (++retries > TFTP_RETRIES) {
        chprintf(chp, "tftp: transfer timed out after %lu bytes\r\n",
                 (unsigned long)total);
        goto done;
      }
      err = peer_set ? tftp_send(conn, &address, port, ack, sizeof(ack)) :
                       tftp_send(conn, &address, port, request, request_len);
      if (err != ERR_OK) {
        chprintf(chp, "tftp: retry failed: %d\r\n", (int)err);
        goto done;
      }
      continue;
    }
    if (err != ERR_OK) {
      chprintf(chp, "tftp: receive failed: %d\r\n", (int)err);
      goto done;
    }
    if (!ip_addr_cmp(netbuf_fromaddr(packet), &address) ||
        (peer_set && netbuf_fromport(packet) != port)) {
      netbuf_delete(packet);
      packet = NULL;
      continue;
    }
    len = netbuf_len(packet);
    if (len < 4U || len > TFTP_BLOCK_SIZE + 4U ||
        netbuf_copy(packet, buf, len) != len) {
      chprintf(chp, "tftp: invalid packet length %u\r\n", (unsigned)len);
      goto done;
    }
    if (!peer_set) {
      port = netbuf_fromport(packet);
    }
    netbuf_delete(packet);
    packet = NULL;
    opcode = ((u16_t)buf[0] << 8) | buf[1];
    block = ((u16_t)buf[2] << 8) | buf[3];
    if (opcode == 5U) {
      chprintf(chp, "tftp: server error %u\r\n", (unsigned)block);
      goto done;
    }
    if (opcode != 3U || (!peer_set && block != 1U)) {
      chprintf(chp, "tftp: unexpected packet opcode %u block %u\r\n",
               (unsigned)opcode, (unsigned)block);
      goto done;
    }
    peer_set = true;
    if (block == expected) {
      UINT written;
      rc = f_write(file, &buf[4], len - 4U, &written);
      if (rc != FR_OK || written != len - 4U) {
        chprintf(chp, "tftp: RAM filesystem write failed: %d (%u/%u bytes)\r\n",
                 (int)rc, (unsigned)written, (unsigned)(len - 4U));
        goto done;
      }
      total += len - 4U;
      expected++;
      retries = 0U;
      if (len < TFTP_BLOCK_SIZE + 4U) {
        rc = f_close(file);
        opened = false;
        if (rc != FR_OK) {
          chprintf(chp, "tftp: file close failed: %d\r\n", (int)rc);
          goto done;
        }
        rc = f_rename(TFTP_TEMP_NAME, name);
        if (rc != FR_OK) {
          chprintf(chp, "tftp: file rename failed: %d\r\n", (int)rc);
          goto done;
        }
        committed = true;
      }
      if (len > 4U && (total % (256U * 1024U)) == 0U && total != 0U) {
        chprintf(chp, "  %lu bytes\r\n", (unsigned long)total);
      }
    }
    else if (block != (u16_t)(expected - 1U)) {
      chprintf(chp, "tftp: unexpected block %u (expected %u)\r\n",
               (unsigned)block, (unsigned)expected);
      goto done;
    }
    ack[0] = 0U;
    ack[1] = 4U;
    ack[2] = (uint8_t)(block >> 8);
    ack[3] = (uint8_t)block;
    err = tftp_send(conn, &address, port, ack, sizeof(ack));
    if (err != ERR_OK) {
      chprintf(chp, "tftp: ACK failed: %d%s\r\n", (int)err,
               committed ? " (file saved)" : "");
      goto done;
    }
    if (committed) {
      chprintf(chp, "Downloaded %s: %lu bytes\r\n", name, (unsigned long)total);
      tftp_dally(chp, conn, &address, port, ack);
      ramfs_sha256(chp, name);
      break;
    }
  }

done:
  if (packet != NULL) {
    netbuf_delete(packet);
  }
  if (conn != NULL) {
    err = netconn_delete(conn);
    if (err != ERR_OK) {
      chprintf(chp, "tftp: UDP cleanup failed: %d\r\n", (int)err);
    }
  }
  if (opened) {
    rc = f_close(file);
    if (rc != FR_OK) {
      chprintf(chp, "tftp: temporary file close failed: %d\r\n", (int)rc);
    }
  }
  if (!committed) {
    rc = f_unlink(TFTP_TEMP_NAME);
    if (rc != FR_OK && rc != FR_NO_FILE) {
      chprintf(chp, "tftp: temporary file removal failed: %d\r\n", (int)rc);
    }
    chHeapFree(file);
  }
}

#endif
