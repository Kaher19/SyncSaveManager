//! Game ID (ID4) <-> title directory name (8 hex digits).

/// True for 4 characters, each `A`-`Z` or `0`-`9`.
pub fn is_valid_id(id: &str) -> bool {
    id.len() == 4 && id.bytes().all(|b| b.is_ascii_uppercase() || b.is_ascii_digit())
}

/// `RSPE` -> `52535045`. None if the ID is invalid.
pub fn id_to_hex(id: &str) -> Option<String> {
    is_valid_id(id).then(|| id.bytes().map(|b| format!("{b:02x}")).collect())
}

/// `52535045` (either case) -> `RSPE`. None unless it decodes to a valid ID.
pub fn hex_to_id(hex: &str) -> Option<String> {
    if hex.len() != 8 || !hex.bytes().all(|b| b.is_ascii_hexdigit()) {
        return None;
    }
    let bytes: Vec<u8> = (0..4)
        .map(|i| u8::from_str_radix(&hex[i * 2..i * 2 + 2], 16).unwrap())
        .collect();
    let id = String::from_utf8(bytes).ok()?;
    is_valid_id(&id).then_some(id)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn round_trips_valid_ids() {
        assert_eq!(id_to_hex("RSPE").as_deref(), Some("52535045"));
        assert_eq!(id_to_hex("RMCJ").as_deref(), Some("524d434a"));
        assert_eq!(hex_to_id("524D434A").as_deref(), Some("RMCJ"));
        assert_eq!(hex_to_id("52535045").as_deref(), Some("RSPE"));
    }

    #[test]
    fn rejects_invalid_ids() {
        for bad in ["", "RSP", "RSPEX", "rspe", "RS-E", "RSPÉ"] {
            assert_eq!(id_to_hex(bad), None, "{bad}");
        }
        for bad in ["5253504", "525350451", "zz535045", "00000000", "72737065"] {
            assert_eq!(hex_to_id(bad), None, "{bad}");
        }
    }
}
