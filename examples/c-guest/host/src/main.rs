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
use std::path::Path;

use risc0_binfmt::ProgramBinary;
use risc0_zkos_v1compat::V1COMPAT_ELF;
use risc0_zkvm::{default_prover, ExecutorEnv};

/// Represents a file to be sent to the guest compiler
struct InputFile {
    filename: String,
    contents: Vec<u8>,
}

/// Build the manifest buffer for multiple input files.
/// 
/// Format:
///   [4 bytes: num_files (u32)]
///   For each file:
///     [4 bytes: filename_len (u32)]
///     [filename_len bytes: filename]
///     [4 bytes: offset from start of buffer (u32)]
///     [4 bytes: size (u32)]
///   [file contents at their specified offsets...]
fn build_manifest(files: &[InputFile]) -> Vec<u8> {
    let num_files = files.len() as u32;
    
    // Calculate the size of the manifest header
    let mut header_size: usize = 4; // num_files
    for file in files {
        header_size += 4; // filename_len
        header_size += file.filename.len(); // filename
        header_size += 4; // offset
        header_size += 4; // size
    }
    
    // Calculate offsets for each file's contents
    let mut offsets = Vec::with_capacity(files.len());
    let mut current_offset = header_size;
    for file in files {
        offsets.push(current_offset as u32);
        current_offset += file.contents.len();
    }
    
    // Build the buffer
    let mut buffer = Vec::with_capacity(current_offset);
    
    // Write num_files
    buffer.extend_from_slice(&num_files.to_le_bytes());
    
    // Write file entries
    for (i, file) in files.iter().enumerate() {
        // Write filename_len
        let filename_len = file.filename.len() as u32;
        buffer.extend_from_slice(&filename_len.to_le_bytes());
        
        // Write filename
        buffer.extend_from_slice(file.filename.as_bytes());
        
        // Write offset
        buffer.extend_from_slice(&offsets[i].to_le_bytes());
        
        // Write size
        let size = file.contents.len() as u32;
        buffer.extend_from_slice(&size.to_le_bytes());
    }
    
    // Write file contents
    for file in files {
        buffer.extend_from_slice(&file.contents);
    }
    
    buffer
}

/// Load input files from a list of paths
fn load_files(paths: &[&str]) -> anyhow::Result<Vec<InputFile>> {
    let mut files = Vec::with_capacity(paths.len());
    for path in paths {
        let contents = fs::read(path)?;
        // Use just the filename (not the full path) as the identifier
        let filename = Path::new(path)
            .file_name()
            .map(|s| s.to_string_lossy().to_string())
            .unwrap_or_else(|| path.to_string());
        files.push(InputFile { filename, contents });
    }
    Ok(files)
}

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

    // Load input files (first file is the main file to compile)
    // Add additional files here for #include support
    let input_files = load_files(&["./main.c"])?;
    
    // Build the manifest buffer
    let manifest = build_manifest(&input_files);
    let bytes_i8: Vec<i8> = manifest.iter().map(|&b| b as i8).collect();

    let env = ExecutorEnv::builder()
        .write_slice(&bytes_i8)
        .build()
        .unwrap();
    let prover = default_prover();

    // Produce a receipt by proving the specified ELF binary.
    let receipt = prover.prove(env, &consensus_elf)?.receipt;

    // Save the receipt to a file for offline verification
    let receipt_bytes = bincode::serialize(&receipt)?;
    fs::create_dir_all("out").ok();
    fs::write("out/receipt.bin", receipt_bytes)?;

    Ok(())
}
