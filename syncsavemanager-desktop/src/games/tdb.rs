//! GameTDB's `wiitdb.xml` (https://www.gametdb.com): game details by ID4.
//! A tag scanner, not an XML parser: the file is machine-written and we read a handful of known tags.

use std::collections::HashMap;

#[derive(Clone, Debug, Default, PartialEq)]
pub struct GameInfo {
    pub title: String,
    pub region: String,
    pub developer: String,
    pub publisher: String,
    pub year: String,
    pub genres: String,
    pub players: u32,
    pub online_players: u32,
    pub rating: String,
}

fn between<'a>(s: &'a str, open: &str, close: &str) -> Option<&'a str> {
    let a = s.find(open)? + open.len();
    let b = s[a..].find(close)? + a;
    Some(&s[a..b])
}

/// Value of `attr="..."` in the first `<tag ...>` found.
fn attr<'a>(s: &'a str, tag: &str, attr: &str) -> Option<&'a str> {
    let at = s.find(&format!("<{tag} "))?;
    let end = s[at..].find('>')? + at;
    between(&s[at..end], &format!("{attr}=\""), "\"")
}

fn unescape(s: &str) -> String {
    s.replace("&lt;", "<").replace("&gt;", ">").replace("&quot;", "\"").replace("&apos;", "'").replace("&amp;", "&").trim().to_string()
}

fn title_in(game: &str, lang: &str) -> Option<String> {
    let block = between(game, &format!("<locale lang=\"{lang}\">"), "</locale>")?;
    let t = unescape(between(block, "<title>", "</title>")?);
    (!t.is_empty()).then_some(t)
}

/// Parses the whole file. The first `<game>` per ID4 wins: official releases come before hacks (RMCE01 before RMCE02).
pub fn parse(xml: &str, lang: &str) -> HashMap<String, GameInfo> {
    let mut out = HashMap::new();
    for game in xml.split("<game ").skip(1) {
        let game = game.split("</game>").next().unwrap_or(game);
        let Some(id) = between(game, "<id>", "</id>") else { continue };
        if id.len() < 4 || !id.is_ascii() {
            continue;
        }
        let id4 = id[..4].to_string();
        if out.contains_key(&id4) {
            continue;
        }
        let text = |t: &str| between(game, &format!("<{t}>"), &format!("</{t}>")).map(unescape).unwrap_or_default();
        let num = |t: &str| attr(game, t, "players").and_then(|p| p.parse().ok()).unwrap_or(0);
        let title = title_in(game, lang)
            .or_else(|| title_in(game, "EN"))
            .or_else(|| game.split('>').next().and_then(|h| between(h, "name=\"", "\"")).map(unescape))
            .unwrap_or_default();
        out.insert(
            id4,
            GameInfo {
                title,
                region: text("region"),
                developer: text("developer"),
                publisher: text("publisher"),
                year: attr(game, "date", "year").unwrap_or("").to_string(),
                genres: text("genre"),
                players: num("input"),
                online_players: num("wi-fi"),
                rating: attr(game, "rating", "value").map(|v| format!("{} {v}", attr(game, "rating", "type").unwrap_or(""))).unwrap_or_default().trim().to_string(),
            },
        );
    }
    out
}

#[cfg(test)]
mod tests {
    use super::*;

    const XML: &str = r#"<?xml version="1.0"?><datafile>
<game name="Wii Sports (USA) (EN)">
  <id>RSPE01</id><region>NTSC-U</region>
  <locale lang="EN"><title>Wii Sports</title><synopsis/></locale>
  <locale lang="ES"><title>Wii Sports ES</title><synopsis>x</synopsis></locale>
  <developer>Nintendo EAD</developer><publisher>Nintendo</publisher>
  <date year="2006" month="11" day="19"/><genre>sports,party</genre>
  <rating type="ESRB" value="E"><descriptor>mild violence</descriptor></rating>
  <wi-fi players="0"><feature>messageboard</feature></wi-fi>
  <input players="4"><control type="wiimote" required="true"/></input>
</game>
<game name="Mario Kart Wii (USA)"><id>RMCE01</id><locale lang="EN"><title>Mario Kart Wii</title></locale><publisher>Nintendo</publisher><wi-fi players="12"></wi-fi></game>
<game name="Wiimms MKW Fun"><id>RMCE02</id><locale lang="EN"><title>Wiimms MKW Fun</title></locale></game>
<game name="Tom &amp; Jerry (Fan disc)"><id>WFSF</id><locale lang="EN"><title></title></locale><publisher/></game>
</datafile>"#;

    #[test]
    fn picks_locale_then_english() {
        let db = parse(XML, "ES");
        let s = &db["RSPE"];
        assert_eq!(s.title, "Wii Sports ES");
        assert_eq!((s.region.as_str(), s.publisher.as_str(), s.year.as_str()), ("NTSC-U", "Nintendo", "2006"));
        assert_eq!((s.players, s.online_players, s.rating.as_str(), s.genres.as_str()), (4, 0, "ESRB E", "sports,party"));
        assert_eq!(db["RMCE"].title, "Mario Kart Wii"); // no ES locale
        assert_eq!(parse(XML, "EN")["RSPE"].title, "Wii Sports");
    }

    #[test]
    fn first_release_wins_and_name_is_the_fallback() {
        let db = parse(XML, "ES");
        assert_eq!(db["RMCE"].online_players, 12); // RMCE01, not the RMCE02 hack
        assert_eq!(db["WFSF"].title, "Tom & Jerry (Fan disc)");
        assert_eq!(db["WFSF"].publisher, "");
        assert_eq!(db.len(), 3);
    }
}

#[cfg(test)]
#[test]
#[ignore] // needs a downloaded wiitdb.xml: SSM_TDB=<path> cargo test real_file -- --ignored
fn real_file() {
    let xml = std::fs::read_to_string(std::env::var("SSM_TDB").unwrap()).unwrap();
    let t = std::time::Instant::now();
    let db = parse(&xml, "ES");
    eprintln!("{} games in {:?}", db.len(), t.elapsed());
    eprintln!("{:?}", db["RSBE"]);
    assert!(db.len() > 3500); // 3 992 distinct ID4s in the Dec 2026 file
}
