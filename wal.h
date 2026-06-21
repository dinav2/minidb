#include <stdio.h>

#include "page.h"
#include "types.h"

#define WAL_RECORD_PAGE_WRITE 0
#define WAL_RECORD_COMMIT 1
#define WAL_RECORD_ABORT 2

#define MAX_WAL_TRANSACTIONS 4096

typedef struct {
  u32 *lsns;
  u32 capacity;
} WALIndex;

typedef struct {
  FILE *fp;
  WALIndex wal_index;
  u32 current_lsn;
} WAL;

typedef struct {
  u32 magic;
  u32 version;
  u32 last_lsn;
} WALFileHeader;

typedef struct {
  u32 lsn_id;
  u32 transaction_id;
  u16 record_type;
  u32 record_size;
  u64 checksum;
} WALRecordHeader;

typedef struct {
  u32 page_id;
  Page before_data;
  Page after_data;
} WALPagePayload;

int wal_open(WAL *wal, const char *filename);
