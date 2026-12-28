use std::collections::HashSet;
use std::fs;
use std::path::Path;

#[derive(Debug, Clone, Copy)]
pub struct LanguageDef {
    pub locale: &'static str,
    pub native_name: &'static str,
    pub english_name: &'static str,
    pub suggested_timezones: &'static [&'static str],
    pub suggested_keymaps: &'static [&'static str],
}

/// Exact list of languages supported by CutefishOS (en_US native + all 21 Cutefish po translations).
pub const CUTEFISH_LANGUAGES: &[LanguageDef] = &[
    LanguageDef {
        locale: "en_US.UTF-8",
        native_name: "English (United States)",
        english_name: "English (United States)",
        suggested_timezones: &[
            "America/New_York",
            "America/Chicago",
            "America/Denver",
            "America/Los_Angeles",
            "America/Anchorage",
            "Pacific/Honolulu",
            "Europe/London",
            "UTC",
        ],
        suggested_keymaps: &["us", "gb", "ca", "au"],
    },
    LanguageDef {
        locale: "pt_BR.UTF-8",
        native_name: "Português (Brasil)",
        english_name: "Portuguese (Brazil)",
        suggested_timezones: &[
            "America/Sao_Paulo",
            "America/Manaus",
            "America/Fortaleza",
            "America/Belem",
            "America/Cuiaba",
            "America/Recife",
            "America/Bahia",
            "America/Rio_Branco",
        ],
        suggested_keymaps: &["br", "us", "pt"],
    },
    LanguageDef {
        locale: "es_ES.UTF-8",
        native_name: "Español",
        english_name: "Spanish",
        suggested_timezones: &[
            "Europe/Madrid",
            "America/Mexico_City",
            "America/Argentina/Buenos_Aires",
            "America/Bogota",
            "America/Santiago",
            "America/Lima",
        ],
        suggested_keymaps: &["es", "latam", "us"],
    },
    LanguageDef {
        locale: "fr_FR.UTF-8",
        native_name: "Français",
        english_name: "French",
        suggested_timezones: &[
            "Europe/Paris",
            "America/Toronto",
            "Europe/Brussels",
            "Europe/Zurich",
        ],
        suggested_keymaps: &["fr", "be", "ch", "ca", "us"],
    },
    LanguageDef {
        locale: "de_DE.UTF-8",
        native_name: "Deutsch",
        english_name: "German",
        suggested_timezones: &["Europe/Berlin", "Europe/Vienna", "Europe/Zurich"],
        suggested_keymaps: &["de", "at", "ch", "us"],
    },
    LanguageDef {
        locale: "it_IT.UTF-8",
        native_name: "Italiano",
        english_name: "Italian",
        suggested_timezones: &["Europe/Rome", "Europe/Zurich"],
        suggested_keymaps: &["it", "ch", "us"],
    },
    LanguageDef {
        locale: "nl_NL.UTF-8",
        native_name: "Nederlands",
        english_name: "Dutch",
        suggested_timezones: &["Europe/Amsterdam", "Europe/Brussels"],
        suggested_keymaps: &["nl", "be", "us"],
    },
    LanguageDef {
        locale: "pl_PL.UTF-8",
        native_name: "Polski",
        english_name: "Polish",
        suggested_timezones: &["Europe/Warsaw"],
        suggested_keymaps: &["pl", "us"],
    },
    LanguageDef {
        locale: "cs_CZ.UTF-8",
        native_name: "Čeština",
        english_name: "Czech",
        suggested_timezones: &["Europe/Prague"],
        suggested_keymaps: &["cz", "us"],
    },
    LanguageDef {
        locale: "sv_SE.UTF-8",
        native_name: "Svenska",
        english_name: "Swedish",
        suggested_timezones: &["Europe/Stockholm"],
        suggested_keymaps: &["se", "us"],
    },
    LanguageDef {
        locale: "tr_TR.UTF-8",
        native_name: "Türkçe",
        english_name: "Turkish",
        suggested_timezones: &["Europe/Istanbul"],
        suggested_keymaps: &["tr", "us"],
    },
    LanguageDef {
        locale: "ru_RU.UTF-8",
        native_name: "Русский",
        english_name: "Russian",
        suggested_timezones: &[
            "Europe/Moscow",
            "Asia/Yekaterinburg",
            "Asia/Novosibirsk",
            "Asia/Vladivostok",
        ],
        suggested_keymaps: &["ru", "us"],
    },
    LanguageDef {
        locale: "uk_UA.UTF-8",
        native_name: "Українська",
        english_name: "Ukrainian",
        suggested_timezones: &["Europe/Kyiv", "Europe/Kiev"],
        suggested_keymaps: &["ua", "us"],
    },
    LanguageDef {
        locale: "ar_EG.UTF-8",
        native_name: "العربية",
        english_name: "Arabic",
        suggested_timezones: &[
            "Africa/Cairo",
            "Asia/Riyadh",
            "Asia/Dubai",
            "Africa/Casablanca",
        ],
        suggested_keymaps: &["ara", "us", "fr"],
    },
    LanguageDef {
        locale: "ja_JP.UTF-8",
        native_name: "日本語",
        english_name: "Japanese",
        suggested_timezones: &["Asia/Tokyo"],
        suggested_keymaps: &["jp", "us"],
    },
    LanguageDef {
        locale: "ko_KR.UTF-8",
        native_name: "한국어",
        english_name: "Korean",
        suggested_timezones: &["Asia/Seoul"],
        suggested_keymaps: &["kr", "us"],
    },
    LanguageDef {
        locale: "zh_CN.UTF-8",
        native_name: "简体中文",
        english_name: "Chinese (Simplified)",
        suggested_timezones: &["Asia/Shanghai", "Asia/Urumqi"],
        suggested_keymaps: &["cn", "us"],
    },
    LanguageDef {
        locale: "zh_TW.UTF-8",
        native_name: "繁體中文 (台灣)",
        english_name: "Chinese (Traditional, Taiwan)",
        suggested_timezones: &["Asia/Taipei"],
        suggested_keymaps: &["tw", "us"],
    },
    LanguageDef {
        locale: "zh_HK.UTF-8",
        native_name: "繁體中文 (香港)",
        english_name: "Chinese (Traditional, Hong Kong)",
        suggested_timezones: &["Asia/Hong_Kong"],
        suggested_keymaps: &["cn", "us", "gb"],
    },
    LanguageDef {
        locale: "id_ID.UTF-8",
        native_name: "Bahasa Indonesia",
        english_name: "Indonesian",
        suggested_timezones: &["Asia/Jakarta", "Asia/Makassar", "Asia/Jayapura"],
        suggested_keymaps: &["id", "us"],
    },
    LanguageDef {
        locale: "ms_MY.UTF-8",
        native_name: "Bahasa Melayu",
        english_name: "Malay",
        suggested_timezones: &["Asia/Kuala_Lumpur", "Asia/Singapore"],
        suggested_keymaps: &["my", "us"],
    },
    LanguageDef {
        locale: "vi_VN.UTF-8",
        native_name: "Tiếng Việt",
        english_name: "Vietnamese",
        suggested_timezones: &["Asia/Ho_Chi_Minh"],
        suggested_keymaps: &["vn", "us"],
    },
];

#[derive(Debug, Clone, serde::Serialize)]
pub struct KeymapDef {
    pub xkb: String,
    pub vconsole: String,
    pub label: String,
}

pub const KNOWN_KEYMAPS: &[(&str, &str, &str)] = &[
    ("us", "us", "English (US)"),
    ("br", "br-abnt2", "Português (Brasil ABNT2)"),
    ("pt", "pt-latin1", "Português (Portugal)"),
    ("es", "es", "Español (España)"),
    ("latam", "la-latin1", "Español (Latinoamérica)"),
    ("gb", "uk", "English (UK)"),
    ("ca", "cf", "Canadian (CA)"),
    ("au", "us", "English (Australia)"),
    ("fr", "fr", "Français (AZERTY)"),
    ("be", "be-latin1", "Français / Nederlands (België)"),
    ("ch", "sg", "Deutsch / Français (Schweiz)"),
    ("de", "de-latin1", "Deutsch (QWERTZ)"),
    ("at", "de-latin1", "Deutsch (Österreich)"),
    ("it", "it", "Italiano"),
    ("nl", "nl", "Nederlands"),
    ("pl", "pl", "Polski"),
    ("cz", "cz-lat2", "Čeština"),
    ("sk", "sk-qwerty", "Slovenčina"),
    ("se", "sv-latin1", "Svenska"),
    ("no", "no", "Norsk"),
    ("dk", "dk", "Dansk"),
    ("fi", "fi", "Suomi"),
    ("tr", "trq", "Türkçe (Q)"),
    ("ru", "ru", "Русский"),
    ("ua", "ua", "Українська"),
    ("ara", "us", "العربية (Arabic)"),
    ("jp", "jp106", "日本語 (Japanese)"),
    ("kr", "us", "한국어 (Korean)"),
    ("cn", "us", "中文 (Chinese)"),
    ("tw", "us", "中文 (Taiwan)"),
    ("id", "us", "Bahasa Indonesia"),
    ("my", "us", "Bahasa Melayu"),
    ("vn", "us", "Tiếng Việt"),
    ("hu", "hu", "Magyar (Hungarian)"),
    ("ro", "ro", "Română (Romanian)"),
    ("bg", "bg_bds-utf8", "Български (Bulgarian)"),
    ("gr", "gr", "Ελληνικά (Greek)"),
    ("il", "il", "עברית (Hebrew)"),
    ("hr", "croat", "Hrvatski (Croatian)"),
    ("si", "slovene", "Slovenščina (Slovenian)"),
    ("rs", "sr-cy", "Српски (Serbian)"),
    ("lt", "lt", "Lietuvių (Lithuanian)"),
    ("lv", "lv", "Latviešu (Latvian)"),
    ("ee", "et", "Eesti (Estonian)"),
    ("is", "is-latin1", "Íslenska (Icelandic)"),
    ("ie", "uk", "English (Ireland)"),
    ("in", "us", "Indian"),
    ("th", "us", "ไทย (Thai)"),
    ("ir", "us", "فارسی (Persian)"),
];

pub fn fold_ascii(s: &str) -> String {
    let mut out = String::with_capacity(s.len());
    for ch in s.to_lowercase().chars() {
        match ch {
            'á' | 'à' | 'â' | 'ã' | 'ä' | 'å' | 'ă' => out.push('a'),
            'é' | 'è' | 'ê' | 'ë' | 'ě' => out.push('e'),
            'í' | 'ì' | 'î' | 'ï' | 'ı' => out.push('i'),
            'ó' | 'ò' | 'ô' | 'õ' | 'ö' | 'ø' => out.push('o'),
            'ú' | 'ù' | 'û' | 'ü' | 'ů' => out.push('u'),
            'ç' | 'č' | 'ć' => out.push('c'),
            'ñ' | 'ň' | 'ń' => out.push('n'),
            'š' | 'ş' | 'ś' => out.push('s'),
            'ž' | 'ź' | 'ż' => out.push('z'),
            'ł' => out.push('l'),
            'ğ' => out.push('g'),
            'ř' => out.push('r'),
            'ý' => out.push('y'),
            'ß' => out.push_str("ss"),
            other => out.push(other),
        }
    }
    out
}

pub fn matches_query(haystack: &str, query: &str) -> bool {
    let q = fold_ascii(query.trim());
    if q.is_empty() {
        return true;
    }
    let h = fold_ascii(haystack);
    q.split_whitespace().all(|tok| h.contains(tok))
}

pub fn load_all_timezones() -> Vec<String> {
    let base = if Path::new("/System/Resources/zoneinfo").is_dir() {
        Path::new("/System/Resources/zoneinfo")
    } else {
        Path::new("/usr/share/zoneinfo")
    };

    let skip_top: HashSet<&str> = [
        "posix", "right", "Etc", "SystemV", "US", "Canada", "Brazil", "Mexico", "Chile",
    ]
    .into_iter()
    .collect();

    let mut zones = Vec::new();
    collect_zones(base, base, &skip_top, &mut zones);
    zones.sort();
    zones.dedup();
    if !zones.iter().any(|z| z == "UTC") {
        zones.push("UTC".to_string());
    }
    zones
}

fn collect_zones(base: &Path, dir: &Path, skip_top: &HashSet<&str>, out: &mut Vec<String>) {
    let Ok(rd) = fs::read_dir(dir) else {
        return;
    };
    for entry in rd.flatten() {
        let Ok(ft) = entry.file_type() else {
            continue;
        };
        let path = entry.path();
        let Ok(rel) = path.strip_prefix(base) else {
            continue;
        };
        let Some(rel_str) = rel.to_str() else {
            continue;
        };
        if let Some(first) = rel_str.split('/').next() {
            if skip_top.contains(first) {
                continue;
            }
        }
        if ft.is_dir() {
            collect_zones(base, &path, skip_top, out);
        } else if path.is_file() && rel_str.contains('/') {
            // Only standard Region/City zones (starts with uppercase letter)
            if rel_str
                .chars()
                .next()
                .map(|c| c.is_ascii_uppercase())
                .unwrap_or(false)
            {
                out.push(rel_str.to_string());
            }
        }
    }
}

/// Returns (timezone_name, is_suggested) with primary timezones for `lang` first.
pub fn ordered_timezones(all_tz: &[String], lang: &LanguageDef) -> Vec<(String, bool)> {
    let mut result = Vec::with_capacity(all_tz.len());
    let mut seen = HashSet::new();

    for &tz in lang.suggested_timezones {
        if all_tz.iter().any(|z| z == tz) || tz == "UTC" {
            if seen.insert(tz.to_string()) {
                result.push((tz.to_string(), true));
            }
        }
    }
    for tz in all_tz {
        if seen.insert(tz.clone()) {
            result.push((tz.clone(), false));
        }
    }
    result
}

/// Returns (KeymapDef, is_suggested) with primary keymaps for `lang` first.
pub fn ordered_keymaps(lang: &LanguageDef) -> Vec<(KeymapDef, bool)> {
    let all: Vec<KeymapDef> = KNOWN_KEYMAPS
        .iter()
        .map(|(xkb, vc, label)| KeymapDef {
            xkb: (*xkb).to_string(),
            vconsole: (*vc).to_string(),
            label: (*label).to_string(),
        })
        .collect();

    let mut result = Vec::with_capacity(all.len());
    let mut seen = HashSet::new();

    for &code in lang.suggested_keymaps {
        if let Some(km) = all.iter().find(|k| k.xkb == code) {
            if seen.insert(km.xkb.clone()) {
                result.push((km.clone(), true));
            }
        }
    }
    for km in all {
        if seen.insert(km.xkb.clone()) {
            result.push((km, false));
        }
    }
    result
}
