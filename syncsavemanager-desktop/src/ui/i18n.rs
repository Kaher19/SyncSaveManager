//! English/Spanish strings for the window (spec/SPEC-desktop-ui.md, "Strings").

use std::sync::OnceLock;

pub fn spanish() -> bool {
    static ES: OnceLock<bool> = OnceLock::new();
    *ES.get_or_init(|| {
        #[cfg(windows)]
        {
            #[link(name = "kernel32")]
            unsafe extern "system" {
                fn GetUserDefaultUILanguage() -> u16;
            }
            // SAFETY: no arguments, no side effects.
            (unsafe { GetUserDefaultUILanguage() } & 0x3ff) == 0x0a // LANG_SPANISH
        }
        #[cfg(not(windows))]
        {
            is_spanish_locale(["LC_ALL", "LC_MESSAGES", "LANG"].iter().filter_map(|k| std::env::var(k).ok()).find(|v| !v.is_empty()).as_deref())
        }
    })
}

#[cfg_attr(windows, allow(dead_code))]
pub fn is_spanish_locale(locale: Option<&str>) -> bool {
    locale.is_some_and(|l| l.starts_with("es"))
}

/// The UI text for an English msgid (the msgid itself when there's no Spanish).
pub fn tr(en: &'static str) -> &'static str {
    if !spanish() {
        return en;
    }
    match en {
        "Up to date" => "Al día",
        "Pending upload" => "Pendiente de subir",
        "Pending download" => "Pendiente de bajar",
        "Conflict" => "Conflicto",
        "Unverified" => "No verificado",
        "No cloud" => "Sin nube",
        "Cloud" => "Nube",
        "Active" => "Activa",
        "Off" => "Desactivada",
        "Signed out" => "Sin sesión",
        "Offline" => "Sin conexión",
        "Error" => "Error",
        "Mode" => "Modo",
        "Automatic" => "Automático",
        "Ask first" => "Preguntar",
        "Backup only" => "Solo respaldar",
        "Last sync" => "Última sincronización",
        "never" => "nunca",
        "just now" => "ahora mismo",
        "%d min ago" => "hace %d min",
        "%d h ago" => "hace %d h",
        "%d days ago" => "hace %d días",
        "Game" => "Juego",
        "State" => "Estado",
        "Wii (last check)" => "Wii (última revisión)",
        "No saves yet in Dolphin or Google Drive." => "Aún no hay partidas en Dolphin ni en Google Drive.",
        "Dolphin's save folder was not found." => "No se encontró la carpeta de partidas de Dolphin.",
        "Start SyncSaveManager with --dolphin-dir <folder>." => "Inicia SyncSaveManager con --dolphin-dir <carpeta>.",
        "Could not start: %s" => "No se pudo iniciar: %s",
        "Allow new console" => "Permitir nueva consola",
        "Waiting for a Wii: click Pair on it." => "Esperando una Wii: haz clic en Emparejar en ella.",
        "Publisher" => "Editor",
        "Year" => "Año",
        "Genre" => "Género",
        "Players" => "Jugadores",
        "%s online" => "%s en línea",
        "Game data: GameTDB (%s)" => "Datos de juegos: GameTDB (%s)",
        "Game data: GameTDB (not downloaded yet)" => "Datos de juegos: GameTDB (aún no descargados)",
        "Connect Google Drive" => "Conectar con Google Drive",
        "Disconnect Google Drive" => "Desconectar Google Drive",
        "Finish signing in in your browser..." => "Termina de iniciar sesión en tu navegador...",
        "Connected to Google Drive." => "Conectado con Google Drive.",
        "Disconnected from Google Drive." => "Desconectado de Google Drive.",
        "Pair this Wii?" => "¿Emparejar esta Wii?",
        "Check that the Wii shows the same code:" => "Comprueba que la Wii muestra el mismo código:",
        "Approve" => "Aprobar",
        "Reject" => "Rechazar",
        "%s paired." => "%s emparejada.",
        "Rejected." => "Rechazado.",
        "Consoles (%d)" => "Consolas (%d)",
        "Revoke" => "Revocar",
        "%s can no longer sync." => "%s ya no puede sincronizar.",
        "Keep PC" => "Usar la de la PC",
        "Keep cloud" => "Usar la de la nube",
        "%s resolved; the replaced copy was backed up." => "%s resuelto; la copia reemplazada se respaldó.",
        "About" => "Acerca de",
        "Not affiliated with Nintendo or the Dolphin project." => "No afiliado a Nintendo ni al proyecto Dolphin.",
        "Font: Space Grotesk (SIL Open Font License)." => "Tipografía: Space Grotesk (SIL Open Font License).",
        "Uploading %s to Google Drive..." => "Subiendo %s a Google Drive...",
        "Downloading %s from Google Drive..." => "Bajando %s de Google Drive...",
        "You're all set!" => "¡Todo listo!",
        "SyncSaveManager is now connected to your Google Drive." => "SyncSaveManager ya está conectado a tu Google Drive.",
        "Your Wii saves will travel safely between your console, Dolphin and the cloud. Happy gaming! ✨" => "Tus partidas de Wii viajarán seguras entre tu consola, Dolphin y la nube. ¡A jugar! ✨",
        "Something went wrong" => "Algo salió mal",
        "SyncSaveManager could not connect to Google Drive." => "SyncSaveManager no pudo conectarse a Google Drive.",
        "Go back to the app and try again. Your saves were not touched. 💾" => "Vuelve a la app e inténtalo de nuevo. Tus partidas no se tocaron. 💾",
        "You can close this tab and go back to SyncSaveManager." => "Puedes cerrar esta pestaña y volver a SyncSaveManager.",
        "This PC" => "Esta PC",
        "Enter this address on the Wii if it can't find the PC." => "Escribe esta dirección en la Wii si no encuentra la PC.",
        "Last Wii contact" => "Último contacto de la Wii",
        "No Wii has contacted this PC yet" => "Ninguna Wii se ha comunicado con esta PC todavía",
        "If the Wii keeps looking for the PC: check both are on the same network, allow SyncSaveManager in the firewall for private networks (UDP 48200, TCP 48201), or enter this PC's address on the Wii." => "Si la Wii sigue buscando la PC: revisa que ambos estén en la misma red, permite SyncSaveManager en el firewall para redes privadas (UDP 48200, TCP 48201) o escribe la dirección de esta PC en la Wii.",
        "Close SyncSaveManager?" => "¿Cerrar SyncSaveManager?",
        "In the tray it keeps running, so your Wii and Google Drive can still sync." => "En la bandeja sigue funcionando, así tu Wii y Google Drive pueden seguir sincronizando.",
        "Minimize to tray" => "Minimizar a la bandeja",
        "Exit" => "Salir",
        "Cancel" => "Cancelar",
        "Open" => "Abrir",
        "Quit" => "Salir",
        _ => en,
    }
}

/// `tr` for msgids with one `%d` or `%s`.
pub fn trf(en: &'static str, arg: impl std::fmt::Display) -> String {
    let t = tr(en);
    t.replacen("%d", &arg.to_string(), 1).replacen("%s", &arg.to_string(), 1)
}

/// "5 min ago" from two UNIX times.
pub fn ago(now: u64, then: u64) -> String {
    let m = now.saturating_sub(then) / 60;
    match m {
        0 => tr("just now").into(),
        1..=59 => trf("%d min ago", m),
        60..=2879 => trf("%d h ago", m / 60),
        _ => trf("%d days ago", m / 1440),
    }
}

/// Seconds since 1970 for a `YYYYMMDD-HHMMSS` UTC timestamp (backup::timestamp's format).
pub fn parse_timestamp(ts: &str) -> Option<u64> {
    let n = |r: std::ops::Range<usize>| ts.get(r)?.parse::<i64>().ok();
    let (y, mo, d) = (n(0..4)?, n(4..6)?, n(6..8)?);
    let (h, mi, s) = (n(9..11)?, n(11..13)?, n(13..15)?);
    // days-from-civil (Howard Hinnant), the inverse of backup::timestamp
    let y = if mo <= 2 { y - 1 } else { y };
    let era = y.div_euclid(400);
    let yoe = y - era * 400;
    let doy = (153 * (if mo > 2 { mo - 3 } else { mo + 9 }) + 2) / 5 + d - 1;
    let days = era * 146_097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719_468;
    u64::try_from(days * 86_400 + h * 3600 + mi * 60 + s).ok()
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn time_and_locale() {
        for secs in [0u64, 951_782_400, 1_796_563_502] {
            assert_eq!(parse_timestamp(&crate::save::backup::timestamp(secs)), Some(secs));
        }
        assert_eq!(parse_timestamp("garbage"), None);
        let base = 1_000_000;
        assert!(ago(base + 30, base).contains(tr("just now")));
        assert!(ago(base + 5 * 60, base).contains('5'));
        assert!(ago(base + 3 * 3600, base).contains('3'));
        assert!(is_spanish_locale(Some("es_MX.UTF-8")) && !is_spanish_locale(Some("en_US.UTF-8")) && !is_spanish_locale(None));
    }
}
