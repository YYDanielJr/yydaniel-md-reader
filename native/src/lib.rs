//! C ABI used by the Qt preview's single render worker.
use mermaid_rs_renderer::{LayoutConfig, Theme, compute_layout, parse_mermaid_strict, render_svg};
use ratex_layout::{LayoutOptions, layout, to_display_list, validate_layout};
use ratex_parser::parser::parse;
use ratex_svg::{SvgColorSyntax, SvgOptions, render_to_svg_with_color_syntax};
use ratex_types::{color::Color, math_style::MathStyle};
use std::ffi::{CString, c_char};
use std::{panic, ptr, slice, str};

fn formula(input: &str, display: bool, dark: bool) -> Option<String> {
    if input.len() > 4096 {
        return None;
    }
    let style = if display {
        MathStyle::Display
    } else {
        MathStyle::Text
    };
    let ink = Color::from_hex(if dark { "#f0f2f5" } else { "#1f2630" })?;
    let options = LayoutOptions::default().with_style(style).with_color(ink);
    let ast = parse(input).ok()?;
    let boxes = layout(&ast, &options);
    validate_layout(&boxes).ok()?;
    let list = to_display_list(&boxes);
    if list.items.is_empty()
        || list.items.len() > 2048
        || list.width > 240.
        || list.height + list.depth > 120.
    {
        return None;
    }
    let settings = SvgOptions {
        font_size: if display { 22. } else { 19. },
        padding: if display { 6. } else { 2. },
        embed_glyphs: true,
        ..SvgOptions::default()
    };
    Some(render_to_svg_with_color_syntax(
        &list,
        &settings,
        SvgColorSyntax::Rgb,
    ))
}

fn diagram(input: &str, dark: bool) -> Option<String> {
    if input.lines().count() > 256 || input.matches(';').count() > 256 {
        return None;
    }
    let graph = parse_mermaid_strict(input).ok()?.graph;
    if graph.nodes.len() > 160 || graph.edges.len() > 320 || graph.subgraphs.len() > 64 {
        return None;
    }
    let mut theme = if dark { Theme::dark() } else { Theme::modern() };
    theme.font_family = if cfg!(windows) {
        "Segoe UI"
    } else {
        "sans-serif"
    }
    .into();
    theme.font_size = 16.;
    theme.background = if dark { "#292b2f" } else { "#ffffff" }.into();
    theme.edge_label_background = theme.background.clone();
    theme.primary_color = if dark { "#263f55" } else { "#eaf4ff" }.into();
    theme.primary_border_color = if dark { "#76caff" } else { "#3185cc" }.into();
    theme.primary_text_color = if dark { "#f0f2f5" } else { "#153555" }.into();
    theme.text_color = theme.primary_text_color.clone();
    theme.line_color = if dark { "#b4c9da" } else { "#506d87" }.into();
    theme.sequence_actor_fill = theme.primary_color.clone();
    theme.sequence_actor_border = theme.primary_border_color.clone();
    theme.sequence_actor_line = theme.line_color.clone();
    theme.pie_colors = [
        "#276eb7", "#207e78", "#8460ad", "#b85b36", "#4066ae", "#867035", "#3b7c98", "#974b76",
        "#4d6c44", "#9f554d", "#6366ac", "#687588",
    ]
    .map(str::to_owned);
    theme.pie_section_text_color = "#ffffff".into();
    theme.pie_outer_stroke_color = theme.background.clone();
    theme.pie_stroke_color = theme.background.clone();
    let config = LayoutConfig::default();
    let placed = compute_layout(&graph, &theme, &config);
    Some(render_svg(&placed, &theme, &config))
}

/// # Safety
/// The caller owns 'data' and must keep 'len' bytes readable until this call returns.
/// A non-null result must be released once with inkpage_free_svg.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn inkpage_render_svg(
    data: *const u8,
    len: usize,
    kind: u32,
    dark: u32,
) -> *mut c_char {
    if data.is_null() || len == 0 || len > 16384 {
        return ptr::null_mut();
    }
    panic::catch_unwind(|| {
        let input = str::from_utf8(unsafe { slice::from_raw_parts(data, len) }).ok()?;
        let svg = match kind {
            0 | 1 => formula(input, kind == 1, dark != 0),
            2 => diagram(input, dark != 0),
            _ => None,
        }?;
        if svg.len() > 2 * 1024 * 1024 {
            return None;
        }
        CString::new(svg).ok().map(CString::into_raw)
    })
    .ok()
    .flatten()
    .unwrap_or(ptr::null_mut())
}

/// # Safety
/// 'data' must be null or an unfreed result from inkpage_render_svg.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn inkpage_free_svg(data: *mut c_char) {
    if !data.is_null() {
        drop(unsafe { CString::from_raw(data) });
    }
}
