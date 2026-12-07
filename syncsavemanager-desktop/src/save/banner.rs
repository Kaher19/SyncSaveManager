//! A save's `banner.bin` (Wii save banner): the game's own title, used when GameTDB doesn't know the game.

/// Title (and subtitle, if any) from a `banner.bin`: magic `WIBN`, then UTF-16BE strings of 32 units at 0x20 and 0x60.
pub fn title(bytes: &[u8]) -> Option<String> {
    if bytes.len() < 0xA0 || &bytes[..4] != b"WIBN" {
        return None;
    }
    let text = |at: usize| {
        let units: Vec<u16> = bytes[at..at + 64].chunks(2).map(|c| u16::from_be_bytes([c[0], c[1]])).take_while(|&u| u != 0).collect();
        String::from_utf16_lossy(&units).trim().to_string()
    };
    let title = text(0x20);
    if title.is_empty() {
        return None;
    }
    Some(title)
}

#[cfg(test)]
pub fn fixture(title: &str) -> Vec<u8> {
    let mut b = vec![0u8; 0xA0];
    b[..4].copy_from_slice(b"WIBN");
    for (i, u) in title.encode_utf16().take(32).enumerate() {
        b[0x20 + 2 * i..0x22 + 2 * i].copy_from_slice(&u.to_be_bytes());
    }
    b
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn reads_the_title() {
        assert_eq!(title(&fixture("Wii Sports")).as_deref(), Some("Wii Sports"));
        assert_eq!(title(&fixture("Pokémon")).as_deref(), Some("Pokémon"));
    }

    #[test]
    fn rejects_junk() {
        assert_eq!(title(b"WIBN"), None);
        assert_eq!(title(&vec![0u8; 0xA0]), None);
        assert_eq!(title(&fixture("")), None);
    }
}
