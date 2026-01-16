#include "chibicc.h"
#include "out/platform/platform.h"

// Large buffers in static storage to avoid stack overflow
// (RISC0 stack is only ~2 MiB, these would overflow it)
static uint8_t in_buffer[128 * 1024];  // 512 KiB

int main() {
  init_allocator();
  // TODO introduce entropy into memory image (for zk)
  sha256_state* hasher = init_sha256();
  cg_log_init(hasher);

  // Read input from the host
  size_t read_len = env_read(in_buffer, sizeof(in_buffer));
  if (read_len >= sizeof(in_buffer)) {
    read_len = sizeof(in_buffer) - 1;
  }
  in_buffer[read_len] = '\0';
  // if (read_len + 1 < sizeof(in_buffer)) {
  //   memset(in_buffer + read_len + 1, 0, sizeof(in_buffer) - (read_len + 1));
  // }

  // Hash the input and commit the hash to the journal
  sha256_state* input_hasher = init_sha256();
  sha256_update(input_hasher, in_buffer, read_len);
  Digest* input_hash = sha256_finalize(input_hasher);
  // Commit the input hash (32 bytes = 8 words * 4 bytes/word)
  env_commit(hasher, (const uint8_t *)input_hash, 32);

  env_commit(hasher, (const uint8_t *)".file 1 \"/home/javier/main.c\"\n", 30);

  Token *tok = tokenize(in_buffer);
  Obj *prog = parse(tok);

  // Traverse the AST to emit assembly directly to env_commit.
  codegen(prog, hasher);

  env_exit(hasher, 0);

  return 0;
}
