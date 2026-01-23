#include "chibicc.h"
#include "out/platform/platform.h"

// Large buffers in static storage to avoid stack overflow
// (RISC0 stack is only ~2 MiB, these would overflow it)
static uint8_t in_buffer[128 * 1024];  // 128 KiB

int main() {
  init_allocator();
  // TODO introduce entropy into memory image (for zk)
  sha256_state* hasher = init_sha256();
  cg_log_init(hasher);

  // Read input from the host
  // Input format:
  //   [4 bytes: num_files (uint32_t)]
  //   For each file:
  //     [4 bytes: filename_len (uint32_t)]
  //     [filename_len bytes: filename]
  //     [4 bytes: offset from start of input buffer (uint32_t)]
  //     [4 bytes: size (uint32_t)]
  //   [file contents at their specified offsets...]
  size_t read_len = env_read(in_buffer, sizeof(in_buffer));
  if (read_len >= sizeof(in_buffer)) {
    read_len = sizeof(in_buffer) - 1;
  }

  // Hash the input and commit the hash to the journal
  sha256_state* input_hasher = init_sha256();
  sha256_update(input_hasher, in_buffer, read_len);
  Digest* input_hash = sha256_finalize(input_hasher);
  // Commit the input hash (32 bytes = 8 words * 4 bytes/word)
  env_commit(hasher, (const uint8_t *)input_hash, 32);

  // Parse the manifest and initialize file storage
  init_file_storage(in_buffer, read_len);

  // Get the main file (first file in the manifest)
  char *main_contents = get_main_file_contents();
  char *main_filename = get_main_file_name();
  if (!main_contents || !main_filename) {
    error("no input files in manifest");
  }

  // Emit .file directive with the main filename
  cg_log_print(".file 1 \"%s\"\n", main_filename);

  Token *tok = tokenize(main_contents);
  Token *preprocessed_tok = preprocess(tok);
  Obj *prog = parse(preprocessed_tok);

  // Traverse the AST to emit assembly directly to env_commit.
  codegen(prog, hasher);

  env_exit(hasher, 0);

  return 0;
}
