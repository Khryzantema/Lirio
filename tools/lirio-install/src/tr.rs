use std::collections::HashMap;

pub struct Translator {
    fallback: HashMap<String, String>,
    active: HashMap<String, String>,
}

fn raw_catalog(locale: &str) -> &'static str {
    match locale {
        "en_US.UTF-8" => include_str!("../locales/en_US.json"),
        "pt_BR.UTF-8" => include_str!("../locales/pt_BR.json"),
        "es_ES.UTF-8" => include_str!("../locales/es_ES.json"),
        "fr_FR.UTF-8" => include_str!("../locales/fr_FR.json"),
        "de_DE.UTF-8" => include_str!("../locales/de_DE.json"),
        "it_IT.UTF-8" => include_str!("../locales/it_IT.json"),
        "nl_NL.UTF-8" => include_str!("../locales/nl_NL.json"),
        "pl_PL.UTF-8" => include_str!("../locales/pl_PL.json"),
        "cs_CZ.UTF-8" => include_str!("../locales/cs_CZ.json"),
        "sv_SE.UTF-8" => include_str!("../locales/sv_SE.json"),
        "tr_TR.UTF-8" => include_str!("../locales/tr_TR.json"),
        "ru_RU.UTF-8" => include_str!("../locales/ru_RU.json"),
        "uk_UA.UTF-8" => include_str!("../locales/uk_UA.json"),
        "ar_EG.UTF-8" => include_str!("../locales/ar_EG.json"),
        "ja_JP.UTF-8" => include_str!("../locales/ja_JP.json"),
        "ko_KR.UTF-8" => include_str!("../locales/ko_KR.json"),
        "zh_CN.UTF-8" => include_str!("../locales/zh_CN.json"),
        "zh_TW.UTF-8" => include_str!("../locales/zh_TW.json"),
        "zh_HK.UTF-8" => include_str!("../locales/zh_HK.json"),
        "id_ID.UTF-8" => include_str!("../locales/id_ID.json"),
        "ms_MY.UTF-8" => include_str!("../locales/ms_MY.json"),
        "vi_VN.UTF-8" => include_str!("../locales/vi_VN.json"),
        _ => include_str!("../locales/en_US.json"),
    }
}

fn parse_catalog(raw: &str) -> HashMap<String, String> {
    serde_json::from_str(raw).unwrap_or_default()
}

pub fn all_catalogs() -> HashMap<String, HashMap<String, String>> {
    let mut map = HashMap::new();
    for locale in [
        "en_US.UTF-8",
        "pt_BR.UTF-8",
        "es_ES.UTF-8",
        "fr_FR.UTF-8",
        "de_DE.UTF-8",
        "it_IT.UTF-8",
        "nl_NL.UTF-8",
        "pl_PL.UTF-8",
        "cs_CZ.UTF-8",
        "sv_SE.UTF-8",
        "tr_TR.UTF-8",
        "ru_RU.UTF-8",
        "uk_UA.UTF-8",
        "ar_EG.UTF-8",
        "ja_JP.UTF-8",
        "ko_KR.UTF-8",
        "zh_CN.UTF-8",
        "zh_TW.UTF-8",
        "zh_HK.UTF-8",
        "id_ID.UTF-8",
        "ms_MY.UTF-8",
        "vi_VN.UTF-8",
    ] {
        map.insert(locale.to_string(), parse_catalog(raw_catalog(locale)));
    }
    map
}

impl Translator {
    pub fn new(locale: &str) -> Self {
        let fallback = parse_catalog(include_str!("../locales/en_US.json"));
        let active = parse_catalog(raw_catalog(locale));
        Self { fallback, active }
    }

    pub fn set_locale(&mut self, locale: &str) {
        self.active = parse_catalog(raw_catalog(locale));
    }

    pub fn t<'a>(&'a self, key: &'a str) -> &'a str {
        self.active
            .get(key)
            .or_else(|| self.fallback.get(key))
            .map(|s| s.as_str())
            .unwrap_or(key)
    }

    pub fn tf(&self, key: &str, placeholder: &str, value: &str) -> String {
        self.t(key).replace(placeholder, value)
    }
}
