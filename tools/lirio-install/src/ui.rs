use crate::app::{AccountField, App, HitAction, Screen, ScrollZone};
use crate::i18n::CUTEFISH_LANGUAGES;
use ratatui::{
    layout::{Alignment, Constraint, Direction, Layout, Rect},
    style::{Color, Modifier, Style},
    text::{Line, Span},
    widgets::{Block, BorderType, Borders, Gauge, Paragraph, Wrap},
    Frame,
};

fn draw_button(
    f: &mut Frame,
    hitboxes: &mut Vec<(Rect, HitAction)>,
    area: Rect,
    label: &str,
    bg: Color,
    fg: Color,
    enabled: bool,
    action: HitAction,
) {
    let eff_bg = if enabled { bg } else { Color::DarkGray };
    let eff_fg = if enabled { fg } else { Color::Gray };
    let btn = Paragraph::new(Line::from(Span::styled(
        label,
        Style::default()
            .fg(eff_fg)
            .bg(eff_bg)
            .add_modifier(Modifier::BOLD),
    )))
    .alignment(Alignment::Center)
    .style(Style::default().bg(eff_bg))
    .block(
        Block::default()
            .borders(Borders::ALL)
            .border_type(BorderType::Rounded)
            .border_style(Style::default().fg(eff_bg).bg(eff_bg)),
    );
    f.render_widget(btn, area);
    if enabled {
        hitboxes.push((area, action));
    }
}

pub fn draw_ui(f: &mut Frame, app: &mut App) {
    app.hitboxes.clear();
    app.scroll_zones.clear();
    let area = f.area();

    let outer = Layout::default()
        .direction(Direction::Vertical)
        .constraints([
            Constraint::Length(3), // Header / Stepper
            Constraint::Min(14),   // Body
            Constraint::Length(4), // Footer buttons
        ])
        .margin(1)
        .split(area);

    // Header bar
    let step_idx = match app.screen {
        Screen::Welcome => 0,
        Screen::Disk => 1,
        Screen::Account => 2,
        Screen::Confirm => 3,
        Screen::Installing => 4,
        Screen::Done | Screen::Error => 5,
    };
    let steps = [
        app.tr.t("step_welcome").to_string(),
        app.tr.t("step_disk").to_string(),
        app.tr.t("step_account").to_string(),
        app.tr.t("step_confirm").to_string(),
        app.tr.t("step_install").to_string(),
    ];
    let mut header_spans = vec![
        Span::styled(
            " ✿ Lírio Linux ",
            Style::default()
                .fg(Color::Black)
                .bg(Color::Cyan)
                .add_modifier(Modifier::BOLD),
        ),
        Span::raw("  "),
    ];
    for (i, s) in steps.iter().enumerate() {
        let style = if i == step_idx {
            Style::default()
                .fg(Color::Cyan)
                .add_modifier(Modifier::BOLD | Modifier::UNDERLINED)
        } else if i < step_idx {
            Style::default().fg(Color::Green)
        } else {
            Style::default().fg(Color::DarkGray)
        };
        header_spans.push(Span::styled(s.clone(), style));
        if i + 1 < steps.len() {
            header_spans.push(Span::styled(" › ", Style::default().fg(Color::DarkGray)));
        }
    }
    let header = Paragraph::new(Line::from(header_spans)).block(
        Block::default()
            .borders(Borders::ALL)
            .border_type(BorderType::Rounded)
            .border_style(Style::default().fg(Color::DarkGray)),
    );
    f.render_widget(header, outer[0]);

    // Body
    match app.screen {
        Screen::Welcome => draw_welcome(f, app, outer[1]),
        Screen::Disk => draw_disk(f, app, outer[1]),
        Screen::Account => draw_account(f, app, outer[1]),
        Screen::Confirm => draw_confirm(f, app, outer[1]),
        Screen::Installing => draw_installing(f, app, outer[1]),
        Screen::Done => draw_done(f, app, outer[1]),
        Screen::Error => draw_error(f, app, outer[1]),
    }

    // Footer buttons
    let footer_cols = Layout::default()
        .direction(Direction::Horizontal)
        .constraints([
            Constraint::Length(18),
            Constraint::Min(4),
            Constraint::Length(22),
            Constraint::Length(2),
            Constraint::Length(22),
        ])
        .split(outer[2]);

    let lbl_quit = app.tr.t("btn_quit").to_string();
    let lbl_continue = app.tr.t("btn_continue").to_string();
    let lbl_back = app.tr.t("btn_back").to_string();
    let lbl_refresh = app.tr.t("btn_refresh").to_string();
    let lbl_review = app.tr.t("btn_review").to_string();
    let lbl_install = app.tr.t("btn_install_now").to_string();
    let lbl_close = app.tr.t("btn_close_live").to_string();
    let lbl_reboot = app.tr.t("btn_reboot_now").to_string();
    let lbl_exit = app.tr.t("btn_exit").to_string();

    match app.screen {
        Screen::Welcome => {
            draw_button(
                f,
                &mut app.hitboxes,
                footer_cols[0],
                &lbl_quit,
                Color::DarkGray,
                Color::White,
                true,
                HitAction::Quit,
            );
            draw_button(
                f,
                &mut app.hitboxes,
                footer_cols[4],
                &lbl_continue,
                Color::Cyan,
                Color::Black,
                app.selected_lang.is_some(),
                HitAction::Next,
            );
        }
        Screen::Disk => {
            draw_button(
                f,
                &mut app.hitboxes,
                footer_cols[0],
                &lbl_back,
                Color::DarkGray,
                Color::White,
                true,
                HitAction::Back,
            );
            draw_button(
                f,
                &mut app.hitboxes,
                footer_cols[2],
                &lbl_refresh,
                Color::Blue,
                Color::White,
                true,
                HitAction::RefreshDisks,
            );
            draw_button(
                f,
                &mut app.hitboxes,
                footer_cols[4],
                &lbl_continue,
                Color::Cyan,
                Color::Black,
                app.selected_disk.is_some(),
                HitAction::Next,
            );
        }
        Screen::Account => {
            draw_button(
                f,
                &mut app.hitboxes,
                footer_cols[0],
                &lbl_back,
                Color::DarkGray,
                Color::White,
                true,
                HitAction::Back,
            );
            draw_button(
                f,
                &mut app.hitboxes,
                footer_cols[4],
                &lbl_review,
                Color::Cyan,
                Color::Black,
                true,
                HitAction::Next,
            );
        }
        Screen::Confirm => {
            draw_button(
                f,
                &mut app.hitboxes,
                footer_cols[0],
                &lbl_back,
                Color::DarkGray,
                Color::White,
                true,
                HitAction::Back,
            );
            draw_button(
                f,
                &mut app.hitboxes,
                footer_cols[4],
                &lbl_install,
                Color::Red,
                Color::White,
                true,
                HitAction::StartInstall,
            );
        }
        Screen::Installing => {
            let hint = Paragraph::new(app.tr.t("installing_wait"))
                .style(Style::default().fg(Color::Yellow))
                .alignment(Alignment::Center);
            f.render_widget(hint, outer[2]);
        }
        Screen::Done => {
            draw_button(
                f,
                &mut app.hitboxes,
                footer_cols[0],
                &lbl_close,
                Color::DarkGray,
                Color::White,
                true,
                HitAction::Quit,
            );
            draw_button(
                f,
                &mut app.hitboxes,
                footer_cols[4],
                &lbl_reboot,
                Color::Green,
                Color::Black,
                true,
                HitAction::Reboot,
            );
        }
        Screen::Error => {
            draw_button(
                f,
                &mut app.hitboxes,
                footer_cols[0],
                &lbl_exit,
                Color::DarkGray,
                Color::White,
                true,
                HitAction::Quit,
            );
            draw_button(
                f,
                &mut app.hitboxes,
                footer_cols[4],
                &lbl_back,
                Color::Yellow,
                Color::Black,
                true,
                HitAction::Back,
            );
        }
    }
}

fn draw_welcome(f: &mut Frame, app: &mut App, area: Rect) {
    let cols = Layout::default()
        .direction(Direction::Horizontal)
        .constraints([Constraint::Percentage(46), Constraint::Percentage(54)])
        .split(area);

    let selected_txt = match app.selected_lang {
        Some(i) => {
            let l = &CUTEFISH_LANGUAGES[i];
            format!("{} ({})", l.native_name, l.locale)
        }
        None => app.tr.t("welcome_none_selected").to_string(),
    };
    let info_lines = vec![
        Line::from(""),
        Line::from(Span::styled(
            app.tr.t("welcome_heading"),
            Style::default()
                .fg(Color::Cyan)
                .add_modifier(Modifier::BOLD),
        )),
        Line::from(""),
        Line::from(app.tr.t("welcome_subtitle")),
        Line::from(vec![
            Span::styled(" • ", Style::default().fg(Color::Cyan)),
            Span::raw(app.tr.t("welcome_bullet_erofs")),
        ]),
        Line::from(vec![
            Span::styled(" • ", Style::default().fg(Color::Cyan)),
            Span::raw(app.tr.t("welcome_bullet_btrfs")),
        ]),
        Line::from(vec![
            Span::styled(" • ", Style::default().fg(Color::Cyan)),
            Span::raw(app.tr.t("welcome_bullet_boot")),
        ]),
        Line::from(""),
        Line::from(Span::styled(
            app.tr.t("welcome_selected_lang"),
            Style::default().fg(Color::Gray),
        )),
        Line::from(Span::styled(
            selected_txt,
            Style::default()
                .fg(if app.selected_lang.is_some() {
                    Color::Green
                } else {
                    Color::Yellow
                })
                .add_modifier(Modifier::BOLD),
        )),
        Line::from(""),
        Line::from(Span::styled(
            app.tr.t("welcome_hint"),
            Style::default().fg(Color::DarkGray),
        )),
    ];
    let info = Paragraph::new(info_lines)
        .wrap(Wrap { trim: false })
        .block(
            Block::default()
                .title(app.tr.t("welcome_box_title"))
                .borders(Borders::ALL)
                .border_type(BorderType::Rounded)
                .border_style(Style::default().fg(Color::DarkGray)),
        );
    f.render_widget(info, cols[0]);

    let right_rows = Layout::default()
        .direction(Direction::Vertical)
        .constraints([Constraint::Min(6), Constraint::Length(3)])
        .split(cols[1]);

    let list_block = Block::default()
        .title(app.tr.t("lang_list_title"))
        .borders(Borders::ALL)
        .border_type(BorderType::Rounded)
        .border_style(Style::default().fg(Color::Cyan));
    let list_inner = list_block.inner(right_rows[0]);
    f.render_widget(list_block, right_rows[0]);
    app.scroll_zones.push((right_rows[0], ScrollZone::Lang));

    let visible = (list_inner.height as usize).max(1);
    app.lang_viewport = visible;
    let total = app.filtered_langs.len();
    if app.lang_scroll > total.saturating_sub(visible) {
        app.lang_scroll = total.saturating_sub(visible);
    }

    if app.filtered_langs.is_empty() {
        let empty = Paragraph::new(app.tr.t("lang_none_found"))
            .style(Style::default().fg(Color::Yellow))
            .alignment(Alignment::Center);
        f.render_widget(empty, list_inner);
    } else {
        for (row_off, &lang_idx) in app
            .filtered_langs
            .iter()
            .skip(app.lang_scroll)
            .take(visible)
            .enumerate()
        {
            let lang = &CUTEFISH_LANGUAGES[lang_idx];
            let selected = app.selected_lang == Some(lang_idx);
            let r = Rect {
                x: list_inner.x + 1,
                y: list_inner.y + row_off as u16,
                width: list_inner.width.saturating_sub(2),
                height: 1,
            };
            let label = if lang.native_name == lang.english_name {
                format!("{} {}", if selected { "●" } else { "○" }, lang.native_name)
            } else {
                format!(
                    "{} {}  —  {}",
                    if selected { "●" } else { "○" },
                    lang.native_name,
                    lang.english_name
                )
            };
            let style = if selected {
                Style::default()
                    .fg(Color::Black)
                    .bg(Color::Cyan)
                    .add_modifier(Modifier::BOLD)
            } else {
                Style::default().fg(Color::White)
            };
            f.render_widget(Paragraph::new(label).style(style), r);
            app.hitboxes.push((r, HitAction::SelectLang(lang_idx)));
        }
    }

    let search_text = if app.lang_search.is_empty() {
        Line::from(vec![
            Span::styled("🔍 ", Style::default().fg(Color::Cyan)),
            Span::styled(
                app.tr.t("lang_search_placeholder"),
                Style::default().fg(Color::DarkGray),
            ),
        ])
    } else {
        Line::from(vec![
            Span::styled("🔍 ", Style::default().fg(Color::Cyan)),
            Span::styled(&app.lang_search, Style::default().fg(Color::White)),
            Span::styled("▏", Style::default().fg(Color::Cyan)),
        ])
    };
    let search_box = Paragraph::new(search_text).block(
        Block::default()
            .title(app.tr.t("lang_search_title"))
            .borders(Borders::ALL)
            .border_type(BorderType::Rounded)
            .border_style(Style::default().fg(Color::Cyan)),
    );
    f.render_widget(search_box, right_rows[1]);
}

fn draw_disk(f: &mut Frame, app: &mut App, area: Rect) {
    let block = Block::default()
        .title(app.tr.t("disk_title"))
        .borders(Borders::ALL)
        .border_type(BorderType::Rounded)
        .border_style(Style::default().fg(Color::Cyan));
    let inner = block.inner(area);
    f.render_widget(block, area);

    if app.disks.is_empty() {
        let msg = Paragraph::new(format!("\n{}", app.tr.t("disk_none_found")))
            .style(Style::default().fg(Color::Yellow))
            .alignment(Alignment::Center);
        f.render_widget(msg, inner);
        return;
    }

    let hint_rect = Rect {
        x: inner.x + 2,
        y: inner.y,
        width: inner.width.saturating_sub(4),
        height: 1,
    };
    let hint_msg = if app.selected_disk.is_some() {
        Span::styled(
            app.tr.t("disk_selected_hint"),
            Style::default().fg(Color::Green),
        )
    } else {
        Span::styled(
            app.tr.t("disk_unselected_hint"),
            Style::default().fg(Color::Yellow),
        )
    };
    f.render_widget(Paragraph::new(Line::from(hint_msg)), hint_rect);

    let rem_badge = format!(" {}", app.tr.t("disk_removable"));
    let mut y = inner.y + 2;
    for (idx, disk) in app.disks.iter().enumerate() {
        if y + 3 > inner.y + inner.height {
            break;
        }
        let card_rect = Rect {
            x: inner.x + 2,
            y,
            width: inner.width.saturating_sub(4),
            height: 3,
        };
        let selected = app.selected_disk == Some(idx);
        let border_color = if selected {
            Color::Cyan
        } else {
            Color::DarkGray
        };
        let marker = if selected { "● " } else { "○ " };
        let badge = if disk.removable {
            rem_badge.as_str()
        } else {
            ""
        };

        let line = Line::from(vec![
            Span::styled(
                marker,
                Style::default()
                    .fg(if selected {
                        Color::Cyan
                    } else {
                        Color::DarkGray
                    })
                    .add_modifier(Modifier::BOLD),
            ),
            Span::styled(
                &disk.path,
                Style::default()
                    .fg(Color::White)
                    .add_modifier(Modifier::BOLD),
            ),
            Span::raw("   "),
            Span::styled(
                disk.size_human(),
                Style::default()
                    .fg(Color::Green)
                    .add_modifier(Modifier::BOLD),
            ),
            Span::raw(format!("   {} ({}){}", disk.model, disk.tran, badge)),
        ]);

        let card = Paragraph::new(line).block(
            Block::default()
                .borders(Borders::ALL)
                .border_type(BorderType::Rounded)
                .border_style(Style::default().fg(border_color)),
        );
        f.render_widget(card, card_rect);
        app.hitboxes.push((card_rect, HitAction::SelectDisk(idx)));
        y += 4;
    }
}

fn draw_account(f: &mut Frame, app: &mut App, area: Rect) {
    let block = Block::default()
        .title(app.tr.t("account_title"))
        .borders(Borders::ALL)
        .border_type(BorderType::Rounded)
        .border_style(Style::default().fg(Color::Cyan));
    let inner = block.inner(area);
    f.render_widget(block, area);

    let cols = Layout::default()
        .direction(Direction::Horizontal)
        .constraints([Constraint::Percentage(48), Constraint::Percentage(52)])
        .margin(1)
        .split(inner);

    let fields = [
        (
            AccountField::FullName,
            app.tr.t("field_full_name").to_string(),
            app.full_name.clone(),
            false,
        ),
        (
            AccountField::Username,
            app.tr.t("field_username").to_string(),
            app.username.clone(),
            false,
        ),
        (
            AccountField::Password,
            app.tr.t("field_password").to_string(),
            app.password.clone(),
            true,
        ),
        (
            AccountField::PasswordConfirm,
            app.tr.t("field_password_confirm").to_string(),
            app.password_confirm.clone(),
            true,
        ),
        (
            AccountField::Hostname,
            app.tr.t("field_hostname").to_string(),
            app.hostname.clone(),
            false,
        ),
    ];

    let mut y = cols[0].y;
    for (field, label, val, masked) in fields {
        if y + 3 > cols[0].y + cols[0].height {
            break;
        }
        let rect = Rect {
            x: cols[0].x,
            y,
            width: cols[0].width.saturating_sub(2),
            height: 3,
        };
        let active = app.active_field == field;
        let display = if masked {
            "•".repeat(val.chars().count())
        } else {
            val
        };
        let cursor = if active { "▏" } else { "" };
        let input = Paragraph::new(format!("{}{}", display, cursor))
            .style(Style::default().fg(Color::White))
            .block(
                Block::default()
                    .title(format!(" {} ", label))
                    .borders(Borders::ALL)
                    .border_type(BorderType::Rounded)
                    .border_style(Style::default().fg(if active {
                        Color::Cyan
                    } else {
                        Color::DarkGray
                    })),
            );
        f.render_widget(input, rect);
        app.hitboxes.push((rect, HitAction::FocusField(field)));
        y += 3;
    }

    if let Some(err) = &app.form_error {
        let col_bottom = cols[0].y + cols[0].height;
        if y < col_bottom {
            let err_rect = Rect {
                x: cols[0].x,
                y,
                width: cols[0].width.saturating_sub(2),
                height: (col_bottom - y).min(2),
            };
            let p = Paragraph::new(err.as_str())
                .style(Style::default().fg(Color::Red).add_modifier(Modifier::BOLD))
                .wrap(Wrap { trim: true });
            f.render_widget(p, err_rect);
        }
    }

    let right_rows = Layout::default()
        .direction(Direction::Vertical)
        .constraints([Constraint::Percentage(52), Constraint::Percentage(48)])
        .split(cols[1]);

    // Timezone section
    let tz_split = Layout::default()
        .direction(Direction::Vertical)
        .constraints([Constraint::Min(4), Constraint::Length(3)])
        .split(right_rows[0]);

    let tz_title = app.tr.tf("tz_title", "{tz}", &app.selected_tz);
    let tz_list_block = Block::default()
        .title(tz_title)
        .borders(Borders::ALL)
        .border_type(BorderType::Rounded)
        .border_style(Style::default().fg(if app.active_field == AccountField::TzSearch {
            Color::Cyan
        } else {
            Color::DarkGray
        }));
    let tz_inner = tz_list_block.inner(tz_split[0]);
    f.render_widget(tz_list_block, tz_split[0]);
    app.scroll_zones.push((tz_split[0], ScrollZone::Tz));

    let tz_vis = (tz_inner.height as usize).max(1);
    app.tz_viewport = tz_vis;
    if app.tz_scroll > app.filtered_tzs.len().saturating_sub(tz_vis) {
        app.tz_scroll = app.filtered_tzs.len().saturating_sub(tz_vis);
    }

    for (row_off, &idx) in app
        .filtered_tzs
        .iter()
        .skip(app.tz_scroll)
        .take(tz_vis)
        .enumerate()
    {
        let (tz, suggested) = &app.tz_ordered[idx];
        let r = Rect {
            x: tz_inner.x + 1,
            y: tz_inner.y + row_off as u16,
            width: tz_inner.width.saturating_sub(2),
            height: 1,
        };
        let sel = app.selected_tz == *tz;
        let star = if *suggested { "★ " } else { "  " };
        let text = format!("{} {}{}", if sel { "●" } else { "○" }, star, tz);
        let style = if sel {
            Style::default()
                .fg(Color::Black)
                .bg(Color::Cyan)
                .add_modifier(Modifier::BOLD)
        } else if *suggested {
            Style::default().fg(Color::White)
        } else {
            Style::default().fg(Color::Gray)
        };
        f.render_widget(Paragraph::new(text).style(style), r);
        app.hitboxes.push((r, HitAction::SelectTimezone(tz.clone())));
    }

    let tz_active = app.active_field == AccountField::TzSearch;
    let tz_search_line = if app.tz_search.is_empty() && !tz_active {
        Line::from(Span::styled(
            format!("🔍 {}", app.tr.t("tz_search_placeholder")),
            Style::default().fg(Color::DarkGray),
        ))
    } else {
        Line::from(vec![
            Span::styled("🔍 ", Style::default().fg(Color::Cyan)),
            Span::styled(&app.tz_search, Style::default().fg(Color::White)),
            Span::styled(
                if tz_active { "▏" } else { "" },
                Style::default().fg(Color::Cyan),
            ),
        ])
    };
    let tz_search_box = Paragraph::new(tz_search_line).block(
        Block::default()
            .borders(Borders::ALL)
            .border_type(BorderType::Rounded)
            .border_style(Style::default().fg(if tz_active {
                Color::Cyan
            } else {
                Color::DarkGray
            })),
    );
    f.render_widget(tz_search_box, tz_split[1]);
    app.hitboxes
        .push((tz_split[1], HitAction::FocusField(AccountField::TzSearch)));

    // Keyboard section
    let km_split = Layout::default()
        .direction(Direction::Vertical)
        .constraints([Constraint::Min(4), Constraint::Length(3)])
        .split(right_rows[1]);

    let km_cur = app.selected_keymap();
    let km_title = app.tr.tf("km_title", "{km}", &km_cur.xkb);
    let km_list_block = Block::default()
        .title(km_title)
        .borders(Borders::ALL)
        .border_type(BorderType::Rounded)
        .border_style(Style::default().fg(if app.active_field == AccountField::KmSearch {
            Color::Cyan
        } else {
            Color::DarkGray
        }));
    let km_inner = km_list_block.inner(km_split[0]);
    f.render_widget(km_list_block, km_split[0]);
    app.scroll_zones.push((km_split[0], ScrollZone::Km));

    let km_vis = (km_inner.height as usize).max(1);
    app.km_viewport = km_vis;
    if app.km_scroll > app.filtered_kms.len().saturating_sub(km_vis) {
        app.km_scroll = app.filtered_kms.len().saturating_sub(km_vis);
    }

    for (row_off, &idx) in app
        .filtered_kms
        .iter()
        .skip(app.km_scroll)
        .take(km_vis)
        .enumerate()
    {
        let (km, suggested) = &app.km_ordered[idx];
        let r = Rect {
            x: km_inner.x + 1,
            y: km_inner.y + row_off as u16,
            width: km_inner.width.saturating_sub(2),
            height: 1,
        };
        let sel = app.selected_km_xkb == km.xkb;
        let star = if *suggested { "★ " } else { "  " };
        let text = format!(
            "{} {}{} — {}",
            if sel { "●" } else { "○" },
            star,
            km.xkb,
            km.label
        );
        let style = if sel {
            Style::default()
                .fg(Color::Black)
                .bg(Color::Cyan)
                .add_modifier(Modifier::BOLD)
        } else if *suggested {
            Style::default().fg(Color::White)
        } else {
            Style::default().fg(Color::Gray)
        };
        f.render_widget(Paragraph::new(text).style(style), r);
        app.hitboxes
            .push((r, HitAction::SelectKeymap(km.xkb.clone())));
    }

    let km_active = app.active_field == AccountField::KmSearch;
    let km_search_line = if app.km_search.is_empty() && !km_active {
        Line::from(Span::styled(
            format!("🔍 {}", app.tr.t("km_search_placeholder")),
            Style::default().fg(Color::DarkGray),
        ))
    } else {
        Line::from(vec![
            Span::styled("🔍 ", Style::default().fg(Color::Cyan)),
            Span::styled(&app.km_search, Style::default().fg(Color::White)),
            Span::styled(
                if km_active { "▏" } else { "" },
                Style::default().fg(Color::Cyan),
            ),
        ])
    };
    let km_search_box = Paragraph::new(km_search_line).block(
        Block::default()
            .borders(Borders::ALL)
            .border_type(BorderType::Rounded)
            .border_style(Style::default().fg(if km_active {
                Color::Cyan
            } else {
                Color::DarkGray
            })),
    );
    f.render_widget(km_search_box, km_split[1]);
    app.hitboxes
        .push((km_split[1], HitAction::FocusField(AccountField::KmSearch)));
}

fn draw_confirm(f: &mut Frame, app: &App, area: Rect) {
    let disk_str = app
        .selected_disk
        .and_then(|i| app.disks.get(i))
        .map(|d| format!("{} — {} ({})", d.path, d.size_human(), d.model))
        .unwrap_or_else(|| "—".into());

    let lang = &CUTEFISH_LANGUAGES[app.selected_lang.unwrap_or(0)];
    let km = app.selected_keymap();
    let user_display = if app.full_name.trim().is_empty() {
        app.username.clone()
    } else {
        format!("{} ({})", app.username, app.full_name.trim())
    };

    let lines = vec![
        Line::from(""),
        Line::from(vec![
            Span::styled(
                format!("  {:<20} ", app.tr.t("confirm_lang")),
                Style::default().fg(Color::Gray),
            ),
            Span::styled(
                format!("{} ({})", lang.native_name, lang.locale),
                Style::default().fg(Color::White),
            ),
        ]),
        Line::from(vec![
            Span::styled(
                format!("  {:<20} ", app.tr.t("confirm_disk")),
                Style::default().fg(Color::Gray),
            ),
            Span::styled(
                disk_str,
                Style::default()
                    .fg(Color::Yellow)
                    .add_modifier(Modifier::BOLD),
            ),
        ]),
        Line::from(vec![
            Span::styled(
                format!("  {:<20} ", app.tr.t("confirm_user")),
                Style::default().fg(Color::Gray),
            ),
            Span::styled(user_display, Style::default().fg(Color::White)),
        ]),
        Line::from(vec![
            Span::styled(
                format!("  {:<20} ", app.tr.t("confirm_host")),
                Style::default().fg(Color::Gray),
            ),
            Span::styled(&app.hostname, Style::default().fg(Color::White)),
        ]),
        Line::from(vec![
            Span::styled(
                format!("  {:<20} ", app.tr.t("confirm_tz_km")),
                Style::default().fg(Color::Gray),
            ),
            Span::styled(
                format!("{}  •  {} ({})", app.selected_tz, km.label, km.xkb),
                Style::default().fg(Color::White),
            ),
        ]),
        Line::from(""),
        Line::from(Span::styled(
            format!("  {}", app.tr.t("confirm_layout_heading")),
            Style::default()
                .fg(Color::Cyan)
                .add_modifier(Modifier::BOLD),
        )),
        Line::from(format!("    {}", app.tr.t("confirm_p1"))),
        Line::from(format!("    {}", app.tr.t("confirm_p2"))),
        Line::from(format!("    {}", app.tr.t("confirm_p3"))),
        Line::from(format!("    {}", app.tr.t("confirm_p4"))),
        Line::from(format!("    {}", app.tr.t("confirm_p5"))),
        Line::from(""),
        Line::from(Span::styled(
            format!("  {}", app.tr.t("confirm_warning")),
            Style::default()
                .fg(Color::Red)
                .add_modifier(Modifier::BOLD),
        )),
    ];

    let p = Paragraph::new(lines)
        .wrap(Wrap { trim: false })
        .block(
            Block::default()
                .title(app.tr.t("confirm_title"))
                .borders(Borders::ALL)
                .border_type(BorderType::Rounded)
                .border_style(Style::default().fg(Color::Yellow)),
        );
    f.render_widget(p, area);
}

fn draw_installing(f: &mut Frame, app: &App, area: Rect) {
    let rows = Layout::default()
        .direction(Direction::Vertical)
        .constraints([
            Constraint::Length(3),
            Constraint::Length(8),
            Constraint::Min(4),
        ])
        .split(area);

    let prog_title = app
        .tr
        .tf("installing_progress", "{detail}", &app.progress_detail);
    let pct = app.progress.min(100);
    let gauge = Gauge::default()
        .block(
            Block::default()
                .title(prog_title)
                .borders(Borders::ALL)
                .border_type(BorderType::Rounded)
                .border_style(Style::default().fg(Color::Cyan)),
        )
        .gauge_style(
            Style::default()
                .fg(Color::Cyan)
                .bg(Color::DarkGray)
                .add_modifier(Modifier::BOLD),
        )
        .use_unicode(true)
        .label(Span::styled(
            format!("{}%", pct),
            Style::default()
                .fg(Color::White)
                .add_modifier(Modifier::BOLD),
        ))
        .percent(pct);
    f.render_widget(gauge, rows[0]);

    let step_lines: Vec<Line> = (0..6)
        .map(|i| {
            let s = app.step_label(i);
            if i < app.current_step {
                Line::from(vec![
                    Span::styled("  ✓ ", Style::default().fg(Color::Green)),
                    Span::styled(s, Style::default().fg(Color::Green)),
                ])
            } else if i == app.current_step {
                Line::from(vec![
                    Span::styled("  ▸ ", Style::default().fg(Color::Cyan)),
                    Span::styled(
                        s,
                        Style::default()
                            .fg(Color::White)
                            .add_modifier(Modifier::BOLD),
                    ),
                ])
            } else {
                Line::from(vec![
                    Span::styled("  · ", Style::default().fg(Color::DarkGray)),
                    Span::styled(s, Style::default().fg(Color::DarkGray)),
                ])
            }
        })
        .collect();
    let step_widget = Paragraph::new(step_lines).block(
        Block::default()
            .title(app.tr.t("installing_steps"))
            .borders(Borders::ALL)
            .border_type(BorderType::Rounded)
            .border_style(Style::default().fg(Color::DarkGray)),
    );
    f.render_widget(step_widget, rows[1]);

    let visible_logs = rows[2].height.saturating_sub(2) as usize;
    let start = app.logs.len().saturating_sub(visible_logs);
    let log_lines: Vec<Line> = app
        .logs
        .range(start..)
        .map(|l| Line::from(Span::styled(l.as_str(), Style::default().fg(Color::Gray))))
        .collect();
    let log_widget = Paragraph::new(log_lines)
        .wrap(Wrap { trim: false })
        .block(
            Block::default()
                .title(app.tr.t("installing_log"))
                .borders(Borders::ALL)
                .border_type(BorderType::Rounded)
                .border_style(Style::default().fg(Color::DarkGray)),
        );
    f.render_widget(log_widget, rows[2]);
}

fn draw_done(f: &mut Frame, app: &App, area: Rect) {
    let lines = vec![
        Line::from(""),
        Line::from(Span::styled(
            app.tr.t("done_heading"),
            Style::default()
                .fg(Color::Green)
                .add_modifier(Modifier::BOLD),
        )),
        Line::from(""),
        Line::from(app.tr.t("done_line1")),
        Line::from(app.tr.t("done_line2")),
    ];
    let p = Paragraph::new(lines)
        .alignment(Alignment::Center)
        .block(
            Block::default()
                .title(app.tr.t("done_title"))
                .borders(Borders::ALL)
                .border_type(BorderType::Rounded)
                .border_style(Style::default().fg(Color::Green)),
        );
    f.render_widget(p, area);
}

fn draw_error(f: &mut Frame, app: &App, area: Rect) {
    let lines = vec![
        Line::from(""),
        Line::from(Span::styled(
            app.tr.t("error_heading"),
            Style::default()
                .fg(Color::Red)
                .add_modifier(Modifier::BOLD),
        )),
        Line::from(""),
        Line::from(app.error_message.as_str()),
    ];
    let p = Paragraph::new(lines)
        .wrap(Wrap { trim: false })
        .block(
            Block::default()
                .title(app.tr.t("error_title"))
                .borders(Borders::ALL)
                .border_type(BorderType::Rounded)
                .border_style(Style::default().fg(Color::Red)),
        );
    f.render_widget(p, area);
}
