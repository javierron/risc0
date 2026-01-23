// Copyright 2024 RISC Zero, Inc.
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

use std::fs;

use risc0_binfmt::ProgramBinary;
use risc0_zkos_v1compat::V1COMPAT_ELF;
use risc0_zkvm::{compute_image_id, Receipt};
use sha2::{Sha256, Digest};



fn main() -> anyhow::Result<()> {
    // Initialize tracing. In order to view logs, run `RUST_LOG=info cargo run`
    tracing_subscriber::fmt()
        .with_env_filter(tracing_subscriber::filter::EnvFilter::from_default_env())
        .init();

    // Load built gcc program and compute it's image ID.
    // TODO have the image ID be calculated at compile time, to avoid potential vulnerabilities
    let guest_elf = fs::read("./guest/out/main")?;
    let program_binary = ProgramBinary::new(&guest_elf, V1COMPAT_ELF);
    let consensus_elf = program_binary.encode();
    let consensus_id = compute_image_id(&consensus_elf)?;

    // Read receipt from file and verify it
    let receipt_bytes = fs::read("out/receipt.bin")?;
    let receipt: Receipt = bincode::deserialize(&receipt_bytes)?;
    println!("{:?}", receipt.claim()?.value()?.input.value());
    receipt.verify(consensus_id)?;
    
    // println!("{:?}", receipt.claim()?.value()?.input.value());

    // Extract the journal bytes
    let journal_bytes: Vec<u8> = receipt.journal.bytes;
    
    // First 32 bytes should be the SHA-256 hash of the input
    if journal_bytes.len() < 32 {
        anyhow::bail!("Journal too short to contain input hash");
    }
    let (committed_hash, remainder) = journal_bytes.split_at(32);
    
    // Read the input file and compute its hash independently
    let input_bytes = fs::read("./main.c")?;
    let mut hasher = Sha256::new();
    hasher.update(&input_bytes);
    let computed_hash = hasher.finalize();
    
    // Compare the hashes
    println!("Committed hash: {}", hex::encode(committed_hash));
    println!("Computed hash:  {}", hex::encode(&computed_hash));
    
    // if committed_hash == computed_hash.as_slice() {
    //     println!("✓ Input hash verification PASSED");
    // } else {
    //     anyhow::bail!("✗ Input hash verification FAILED - hashes do not match!");
    // }

    println!("receipt verified, printing output to program.s");
    
    let remainder_str = String::from_utf8_lossy(remainder);
    fs::write("program.s", remainder_str.as_bytes())?;

    Ok(())
}
