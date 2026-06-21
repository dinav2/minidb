#include <errno.h>
#include <stdio.h>

#include "wal.h"

static u32 read_u32(const u8 *p) {
  return ((u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | (u32)p[3]);
}

u64 _wal_checksum(const u8 *data, u32 length) {
  u32 s0 = 0;
  u32 s1 = 0;
  for (u32 i = 0; i + 8 <= length; i += 8) {
    s0 += read_u32(data + i) + s1;
    s1 += read_u32(data + i + sizeof(u32)) + s0;
  }

  return ((u64)s0 << 32) | s1;
}

int wal_open(WAL *wal, const char *filename) {
  wal->fp = fopen(filename, "r+b");

  u8 existed = 1;
  if (!wal->fp) {
    if (errno != ENOENT) {
      fprintf(stderr, "error when opening file: %d\n", errno);
      return 1;
    }

    wal->fp = fopen(filename, "w+b");
    if (!wal->fp) {
      fprintf(stderr, "error when opening file: %d\n", errno);
      return 1;
    }

    existed = 0;
  }

  if (fseek(wal->fp, 0, SEEK_END) != 0) {
    fprintf(stderr, "fseek failed\n");
    return 1;
  }

  long pos = ftell(wal->fp);
  if (pos == -1L) {
    fprintf(stderr, "ftell failed\n");
    return 1;
  }

  if (existed) {
    if (pos == 0) {
      fprintf(stderr, "file corrupted\n");
      return 1;
    }

    if (fseek(wal->fp, 0, SEEK_SET) != 0) {
      fprintf(stderr, "fseek failed\n");
      return 1;
    }

    WALFileHeader header;
    size_t read_elements = fread(&header, sizeof(WALFileHeader), 1, wal->fp);
    if (read_elements != 1) {
      fprintf(stderr, "fread failed\n");
      return 1;
    }

    if (header.magic != 0x57414C31) {
      fprintf(stderr, "WAL's magic number is different, possibly corrupted\n");
      return 1;
    }

    if (header.version != 1) {
      fprintf(stderr, "WAL version is different\n");
      return 1;
    }

    wal->current_lsn = header.last_lsn;

    // i need a two pass scan
    u8 committed[MAX_WAL_TRANSACTIONS] = {0};
    WALRecordHeader record_header;

    for (;;) {
      size_t record =
          fread(&record_header, sizeof(WALRecordHeader), 1, wal->fp);
      if (record == 0) {
        break;
      }

      u64 expected_checksum = record_header.checksum;
      record_header.checksum = 0;

      u64 actual_checksum =
          _wal_checksum((const u8 *)&record_header, sizeof(WALRecordHeader));

      if (expected_checksum != actual_checksum) {
        wal->current_lsn = record_header.lsn_id;
        break;
      }

      record_header.checksum = expected_checksum;

      if (record_header.record_type == WAL_RECORD_COMMIT) {
        committed[record_header.transaction_id] = 1;
      }

      if (record_header.record_type == WAL_RECORD_PAGE_WRITE) {
        fseek(wal->fp, sizeof(WALPagePayload), SEEK_CUR);
      }
    }

    fseek(wal->fp, sizeof(WALFileHeader), SEEK_SET);

    for (;;) {
      size_t record =
          fread(&record_header, sizeof(WALRecordHeader), 1, wal->fp);
      if (record == 0) {
        break;
      }

      if (committed[record_header.transaction_id]) {
        if (record_header.record_type == WAL_RECORD_PAGE_WRITE) {
          WALPagePayload payload;
          size_t read_payload =
              fread(&payload, sizeof(WALPagePayload), 1, wal->fp);
        }
      }
    }

  } else {
    WALFileHeader header = {
        .magic = 0x57414C31,
        .version = 1,
        .last_lsn = 0,
    };

    wal->current_lsn = 0;

    size_t elements = fwrite(&header, sizeof(WALFileHeader), 1, wal->fp);
    if (elements != 1) {
      return 1;
    }
  }

  return 0;
}

void wal_close(WAL *wal) {
  if (!wal->fp) {
    return;
  }

  fclose(wal->fp);
}
