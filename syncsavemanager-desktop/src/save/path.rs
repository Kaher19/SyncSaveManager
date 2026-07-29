//! Validation of file paths inside a save's `data/` directory (security rule, ecosystem spec §9).

const MAX_COMPONENTS: usize = 8;
const MAX_COMPONENT_LEN: usize = 12; // NAND name limit

/// True if `p` is a safe relative path: `/`-separated, no empty/`.`/`..` components,
/// each component 1-12 printable ASCII bytes without `/` or `\`, at most 8 components.
pub fn is_valid_rel_path(p: &str) -> bool {
    let parts: Vec<&str> = p.split('/').collect();
    !p.is_empty()
        && parts.len() <= MAX_COMPONENTS
        && parts.iter().all(|c| {
            !c.is_empty()
                && c.len() <= MAX_COMPONENT_LEN
                && *c != "."
                && *c != ".."
                && c.bytes().all(|b| (0x20..=0x7e).contains(&b) && b != b'\\')
        })
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn accepts_normal_paths() {
        for ok in ["data.bin", "banner.bin", "sub/b.dat", "a/b/c/d/e/f/g/h", "FILE 1.DAT", "123456789012"] {
            assert!(is_valid_rel_path(ok), "{ok}");
        }
    }

    #[test]
    fn rejects_malicious_or_unwritable_paths() {
        for bad in [
            "", "/x", "x/", "../x", "a/../../x", "./x", "a//b", "..", ".", "a\\b", "a\0b",
            "1234567890123", "a/b/c/d/e/f/g/h/i", "caf\u{e9}", "tab\there",
        ] {
            assert!(!is_valid_rel_path(bad), "{bad:?}");
        }
    }
}
