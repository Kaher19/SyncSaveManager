//! Shared save model (spec/SPEC-save-hash.md): game IDs, path rules, canonical hash.

pub mod hash;
pub mod id;
pub mod path;

/// Limits per save (spec/SPEC-save-hash.md).
pub const MAX_FILES: usize = 256;
pub const MAX_BYTES: u64 = 16 * 1024 * 1024;
