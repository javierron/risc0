#!/usr/bin/env python3
"""
Recursively collect all #include dependencies for a C file and copy missing
headers to the input directory.
"""

import os
import re
import shutil
import argparse
from pathlib import Path


def parse_includes(file_path: Path) -> list[tuple[str, bool]]:
    """
    Parse a C file and extract all #include directives.
    
    Returns a list of tuples (include_path, is_system) where:
      - include_path: the path in the #include directive
      - is_system: True if it's a <...> include, False if it's a "..." include
    """
    includes = []
    include_pattern = re.compile(r'^\s*#\s*include\s+([<"])([^>"]+)[>"]', re.MULTILINE)
    
    try:
        with open(file_path, 'r', encoding='utf-8', errors='replace') as f:
            content = f.read()
    except (IOError, OSError) as e:
        print(f"Warning: Could not read {file_path}: {e}")
        return includes
    
    for match in include_pattern.finditer(content):
        bracket = match.group(1)
        include_path = match.group(2)
        is_system = (bracket == '<')
        includes.append((include_path, is_system))
    
    return includes


def find_file_in_paths(include_path: str, search_paths: list[Path], relative_to: Path = None) -> Path | None:
    """
    Find a file in the given search paths.
    
    For local includes ("..."), first check relative to the including file.
    """
    # For local includes, first check relative to the including file
    if relative_to:
        candidate = relative_to.parent / include_path
        if candidate.exists():
            return candidate.resolve()
    
    # Search in all include paths
    for search_path in search_paths:
        candidate = search_path / include_path
        if candidate.exists():
            return candidate.resolve()
    
    return None


def collect_includes(
    start_file: Path,
    input_dir: Path,
    system_include_paths: list[Path],
    processed: set[Path] = None,
    verbose: bool = False
) -> dict[Path, Path]:
    """
    Recursively collect all includes starting from a file.
    
    Returns a dict mapping source file paths to their destination paths in input_dir.
    """
    if processed is None:
        processed = set()
    
    files_to_copy = {}
    start_file = start_file.resolve()
    
    if start_file in processed:
        return files_to_copy
    
    processed.add(start_file)
    
    if verbose:
        print(f"Processing: {start_file}")
    
    includes = parse_includes(start_file)
    
    for include_path, is_system in includes:
        if verbose:
            inc_type = "system" if is_system else "local"
            print(f"  Found {inc_type} include: {include_path}")
        
        # Determine search paths based on include type
        if is_system:
            search_paths = system_include_paths
            relative_to = None
        else:
            # For local includes, also search in input_dir and relative to current file
            search_paths = [input_dir] + system_include_paths
            relative_to = start_file
        
        # Find the source file
        source_file = find_file_in_paths(include_path, search_paths, relative_to)
        
        if source_file is None:
            if verbose:
                print(f"  Warning: Could not find: {include_path}")
            continue
        
        # Determine destination path in input directory
        dest_file = input_dir / include_path
        
        # Check if file needs to be copied (not already in input_dir)
        if not dest_file.exists():
            files_to_copy[source_file] = dest_file
            if verbose:
                print(f"  Will copy: {source_file} -> {dest_file}")
        elif verbose:
            print(f"  Already exists: {dest_file}")
        
        # Recursively process the included file
        if source_file not in processed:
            nested_files = collect_includes(
                source_file,
                input_dir,
                system_include_paths,
                processed,
                verbose
            )
            files_to_copy.update(nested_files)
    
    return files_to_copy


def copy_files(files_to_copy: dict[Path, Path], dry_run: bool = False, verbose: bool = False):
    """Copy files to their destinations, creating directories as needed."""
    for source, dest in sorted(files_to_copy.items()):
        if dry_run:
            print(f"Would copy: {source} -> {dest}")
        else:
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(source, dest)
            if verbose:
                print(f"Copied: {source} -> {dest}")


def main():
    parser = argparse.ArgumentParser(
        description="Collect all #include dependencies for a C file and copy missing headers."
    )
    parser.add_argument(
        "source_file",
        nargs="?",
        default="input/main.c",
        help="The C source file to process (default: input/main.c)"
    )
    parser.add_argument(
        "-o", "--output-dir",
        default="input",
        help="Directory to copy missing includes to (default: input)"
    )
    parser.add_argument(
        "-I", "--include-path",
        action="append",
        dest="include_paths",
        default=[],
        help="Additional include search path (can be specified multiple times)"
    )
    parser.add_argument(
        "--toolchain",
        default=None,
        help="Path to toolchain include directory (auto-detected if not specified)"
    )
    parser.add_argument(
        "-n", "--dry-run",
        action="store_true",
        help="Show what would be copied without actually copying"
    )
    parser.add_argument(
        "-v", "--verbose",
        action="store_true",
        help="Print verbose output"
    )
    
    args = parser.parse_args()
    
    # Resolve paths
    script_dir = Path(__file__).parent.resolve()
    source_file = Path(args.source_file)
    if not source_file.is_absolute():
        source_file = script_dir / source_file
    
    input_dir = Path(args.output_dir)
    if not input_dir.is_absolute():
        input_dir = script_dir / input_dir
    
    # Build list of system include paths
    system_include_paths = []
    
    # Add toolchain include paths
    if args.toolchain:
        toolchain_base = Path(args.toolchain)
    else:
        # Auto-detect: look for riscv32im-linux-x86_64 in the project
        toolchain_base = script_dir / "riscv32im-linux-x86_64"
    
    # Standard newlib include path
    newlib_include = toolchain_base / "riscv32-unknown-elf" / "include"
    if newlib_include.exists():
        system_include_paths.append(newlib_include.resolve())
        if args.verbose:
            print(f"Using newlib include path: {newlib_include}")
    else:
        print(f"Warning: Newlib include path not found: {newlib_include}")
    
    # GCC lib include path (for stddef.h, stdarg.h, etc.)
    gcc_lib_include = toolchain_base / "lib" / "gcc" / "riscv32-unknown-elf"
    if gcc_lib_include.exists():
        # Find the version subdirectory (e.g., 13.2.0)
        for version_dir in sorted(gcc_lib_include.iterdir(), reverse=True):
            gcc_include = version_dir / "include"
            if gcc_include.exists():
                system_include_paths.append(gcc_include.resolve())
                if args.verbose:
                    print(f"Using GCC include path: {gcc_include}")
                break
    
    # Add user-specified include paths
    for inc_path in args.include_paths:
        p = Path(inc_path)
        if not p.is_absolute():
            p = script_dir / p
        if p.exists():
            system_include_paths.append(p.resolve())
        else:
            print(f"Warning: Include path not found: {inc_path}")
    
    # Validate source file
    if not source_file.exists():
        print(f"Error: Source file not found: {source_file}")
        return 1
    
    # Ensure input directory exists
    input_dir.mkdir(parents=True, exist_ok=True)
    
    print(f"Processing: {source_file}")
    print(f"Output directory: {input_dir}")
    print(f"System include paths: {[str(p) for p in system_include_paths]}")
    print()
    
    # Collect all includes
    files_to_copy = collect_includes(
        source_file,
        input_dir,
        system_include_paths,
        verbose=args.verbose
    )
    
    if not files_to_copy:
        print("No files need to be copied - all dependencies are present.")
        return 0
    
    print(f"\nFiles to copy: {len(files_to_copy)}")
    
    # Copy files
    copy_files(files_to_copy, dry_run=args.dry_run, verbose=True)
    
    if args.dry_run:
        print("\n(Dry run - no files were actually copied)")
    else:
        print(f"\nSuccessfully copied {len(files_to_copy)} files to {input_dir}")
    
    return 0


if __name__ == "__main__":
    exit(main())
