#include "shortcuts.h"

#include "graphics/icon_bitmap.h"
#include "graphics/icon_group.h"
#include "pe/pe.h"
#include "pe/resources.h"
#include "text.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace raven {

namespace {

constexpr uint32_t kFlagHasLinkTargetIDList = 1u << 0;
constexpr uint32_t kFlagHasLinkInfo = 1u << 1;
constexpr uint32_t kFlagHasName = 1u << 2;
constexpr uint32_t kFlagHasRelativePath = 1u << 3;
constexpr uint32_t kFlagHasWorkingDir = 1u << 4;
constexpr uint32_t kFlagHasArguments = 1u << 5;
constexpr uint32_t kFlagHasIconLocation = 1u << 6;
constexpr uint32_t kFlagIsUnicode = 1u << 7;

constexpr uint8_t kShellLinkClsid[16] = {
	0x01, 0x14, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00,
	0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46,
};

uint16_t read_u16(std::span<const uint8_t> data, size_t offset)
{
	return uint16_t(data[offset]) | (uint16_t(data[offset + 1]) << 8);
}

uint32_t read_u32(std::span<const uint8_t> data, size_t offset)
{
	return uint32_t(data[offset])
		| (uint32_t(data[offset + 1]) << 8)
		| (uint32_t(data[offset + 2]) << 16)
		| (uint32_t(data[offset + 3]) << 24);
}

int32_t read_i32(std::span<const uint8_t> data, size_t offset)
{
	return static_cast<int32_t>(read_u32(data, offset));
}

std::string to_lower_ascii(std::string_view text)
{
	std::string out(text);
	for (char &ch : out)
		ch = char(std::tolower(static_cast<unsigned char>(ch)));
	return out;
}

std::string fnv1a_hex(std::string_view input)
{
	uint64_t hash = 14695981039346656037ULL;
	for (unsigned char byte : input) {
		hash ^= byte;
		hash *= 1099511628211ULL;
	}
	std::ostringstream out;
	out << std::hex << std::setw(16) << std::setfill('0') << hash;
	return out.str();
}

std::string read_cstr_ansi(std::span<const uint8_t> data, size_t offset, size_t limit)
{
	if (offset >= limit)
		return {};
	size_t end = offset;
	while (end < limit && data[end] != 0)
		++end;
	return std::string(reinterpret_cast<const char *>(data.data() + offset), end - offset);
}

std::string read_cstr_utf16(std::span<const uint8_t> data, size_t offset, size_t limit)
{
	if (offset + 2 > limit)
		return {};
	std::u16string wide;
	for (size_t pos = offset; pos + 2 <= limit; pos += 2) {
		const char16_t unit = read_u16(data, pos);
		if (unit == 0)
			break;
		wide.push_back(unit);
	}
	return to_utf8(wide);
}

std::string read_string_data(std::span<const uint8_t> data, size_t &cursor, bool unicode)
{
	if (cursor + 2 > data.size())
		return {};
	const uint16_t count = read_u16(data, cursor);
	cursor += 2;
	if (unicode) {
		const size_t bytes = size_t(count) * 2;
		if (cursor + bytes > data.size()) {
			cursor = data.size();
			return {};
		}
		std::u16string wide(count, u'\0');
		for (size_t i = 0; i < count; ++i)
			wide[i] = read_u16(data, cursor + i * 2);
		cursor += bytes;
		return to_utf8(wide);
	}
	if (cursor + count > data.size()) {
		cursor = data.size();
		return {};
	}
	std::string out(reinterpret_cast<const char *>(data.data() + cursor), count);
	cursor += count;
	return out;
}

struct ParsedLnk {
	std::string target_path;
	std::string relative_path;
	std::string working_dir;
	std::string arguments;
	std::string description;
	std::string icon_location;
	int32_t icon_index = 0;
};

std::optional<ParsedLnk> parse_lnk(std::span<const uint8_t> data)
{
	if (data.size() < 0x4C)
		return std::nullopt;
	if (read_u32(data, 0) != 0x4C)
		return std::nullopt;
	if (std::memcmp(data.data() + 4, kShellLinkClsid, sizeof(kShellLinkClsid)) != 0)
		return std::nullopt;

	ParsedLnk lnk;
	const uint32_t flags = read_u32(data, 0x14);
	lnk.icon_index = read_i32(data, 0x38);
	const bool unicode = (flags & kFlagIsUnicode) != 0;

	size_t cursor = 0x4C;
	if (flags & kFlagHasLinkTargetIDList) {
		if (cursor + 2 > data.size())
			return std::nullopt;
		const uint16_t idlist_size = read_u16(data, cursor);
		cursor += 2;
		if (cursor + idlist_size > data.size())
			return std::nullopt;
		cursor += idlist_size;
	}

	if (flags & kFlagHasLinkInfo) {
		if (cursor + 4 > data.size())
			return std::nullopt;
		const uint32_t info_size = read_u32(data, cursor);
		if (info_size < 0x1C || cursor + info_size > data.size())
			return std::nullopt;
		const size_t info_end = cursor + info_size;
		const uint32_t info_header_size = read_u32(data, cursor + 4);
		const uint32_t info_flags = read_u32(data, cursor + 8);
		if (info_flags & 1u) { // VolumeIDAndLocalBasePath
			std::string base;
			std::string suffix;
			if (info_header_size >= 0x24 && cursor + 0x24 <= info_end) {
				const uint32_t u_base = read_u32(data, cursor + 0x1C);
				const uint32_t u_suffix = read_u32(data, cursor + 0x20);
				if (u_base > 0 && cursor + u_base < info_end)
					base = read_cstr_utf16(data, cursor + u_base, info_end);
				if (u_suffix > 0 && cursor + u_suffix < info_end)
					suffix = read_cstr_utf16(data, cursor + u_suffix, info_end);
			}
			if (base.empty()) {
				const uint32_t a_base = read_u32(data, cursor + 0x10);
				const uint32_t a_suffix = read_u32(data, cursor + 0x18);
				if (a_base > 0 && cursor + a_base < info_end)
					base = read_cstr_ansi(data, cursor + a_base, info_end);
				if (a_suffix > 0 && cursor + a_suffix < info_end)
					suffix = read_cstr_ansi(data, cursor + a_suffix, info_end);
			}
			if (!base.empty()) {
				lnk.target_path = base;
				if (!suffix.empty()) {
					if (lnk.target_path.back() != '\\' && suffix.front() != '\\')
						lnk.target_path.push_back('\\');
					lnk.target_path += suffix;
				}
			}
		}
		cursor = info_end;
	}

	if (flags & kFlagHasName)
		lnk.description = read_string_data(data, cursor, unicode);
	if (flags & kFlagHasRelativePath)
		lnk.relative_path = read_string_data(data, cursor, unicode);
	if (flags & kFlagHasWorkingDir)
		lnk.working_dir = read_string_data(data, cursor, unicode);
	if (flags & kFlagHasArguments)
		lnk.arguments = read_string_data(data, cursor, unicode);
	if (flags & kFlagHasIconLocation)
		lnk.icon_location = read_string_data(data, cursor, unicode);

	// ExtraData blocks (EnvironmentVariableDataBlock & IconEnvironmentDataBlock).
	while (cursor + 4 <= data.size()) {
		const uint32_t block_size = read_u32(data, cursor);
		if (block_size < 4 || cursor + block_size > data.size())
			break;
		if (block_size >= 8) {
			const uint32_t sig = read_u32(data, cursor + 4);
			if ((sig == 0xA0000001u || sig == 0xA0000007u) && block_size >= 788) {
				std::string expanded = read_cstr_utf16(data, cursor + 268, cursor + 788);
				if (expanded.empty())
					expanded = read_cstr_ansi(data, cursor + 8, cursor + 268);
				if (!expanded.empty()) {
					if (sig == 0xA0000001u && lnk.target_path.empty())
						lnk.target_path = expanded;
					else if (sig == 0xA0000007u && lnk.icon_location.empty())
						lnk.icon_location = expanded;
				}
			}
		}
		cursor += block_size;
	}

	return lnk;
}

std::string expand_windows_env(const std::string &raw, const std::string &user_name)
{
	std::string result;
	result.reserve(raw.size());
	for (size_t i = 0; i < raw.size();) {
		if (raw[i] == '%') {
			const size_t close = raw.find('%', i + 1);
			if (close != std::string::npos && close > i + 1) {
				const std::string var = to_lower_ascii(std::string_view(raw).substr(i + 1, close - i - 1));
				std::optional<std::string> replacement;
				if (var == "userprofile")
					replacement = "C:\\Users\\" + user_name;
				else if (var == "localappdata")
					replacement = "C:\\Users\\" + user_name + "\\AppData\\Local";
				else if (var == "appdata")
					replacement = "C:\\Users\\" + user_name + "\\AppData\\Roaming";
				else if (var == "programfiles")
					replacement = "C:\\Program Files";
				else if (var == "programfiles(x86)")
					replacement = "C:\\Program Files (x86)";
				else if (var == "programdata")
					replacement = "C:\\ProgramData";
				else if (var == "windir" || var == "systemroot")
					replacement = "C:\\Windows";
				if (replacement) {
					result += *replacement;
					i = close + 1;
					continue;
				}
			}
		}
		result.push_back(raw[i++]);
	}
	return result;
}

std::optional<std::filesystem::path> resolve_case_insensitive(const std::filesystem::path &base,
	const std::vector<std::string> &parts)
{
	std::filesystem::path current = base;
	std::error_code ec;
	for (const std::string &part : parts) {
		if (part.empty() || part == ".")
			continue;
		if (part == "..") {
			current = current.parent_path();
			continue;
		}
		std::filesystem::path direct = current / part;
		if (std::filesystem::exists(direct, ec)) {
			current = std::move(direct);
			continue;
		}
		const std::string needle = to_lower_ascii(part);
		bool matched = false;
		for (const auto &entry : std::filesystem::directory_iterator(current, ec)) {
			if (to_lower_ascii(entry.path().filename().string()) == needle) {
				current = entry.path();
				matched = true;
				break;
			}
		}
		if (!matched)
			return std::nullopt;
	}
	return std::filesystem::exists(current, ec) ? std::optional<std::filesystem::path>(current) : std::nullopt;
}

std::vector<std::string> split_windows_components(const std::string &path)
{
	std::vector<std::string> parts;
	std::string current;
	for (char ch : path) {
		if (ch == '\\' || ch == '/') {
			if (!current.empty()) {
				parts.push_back(std::move(current));
				current.clear();
			}
		} else {
			current.push_back(ch);
		}
	}
	if (!current.empty())
		parts.push_back(std::move(current));
	return parts;
}

std::optional<std::filesystem::path> resolve_windows_path(const std::filesystem::path &drive_c,
	const std::filesystem::path &lnk_dir, const std::string &raw, const std::string &user_name)
{
	if (raw.empty())
		return std::nullopt;
	const std::string expanded = expand_windows_env(raw, user_name);
	if (expanded.size() >= 2 && (expanded[0] == 'C' || expanded[0] == 'c') && expanded[1] == ':') {
		return resolve_case_insensitive(drive_c, split_windows_components(expanded.substr(2)));
	}
	if (expanded.size() >= 2 && (expanded[0] == 'Z' || expanded[0] == 'z') && expanded[1] == ':') {
		std::string posix = expanded.substr(2);
		std::replace(posix.begin(), posix.end(), '\\', '/');
		std::error_code ec;
		std::filesystem::path p(posix);
		return std::filesystem::exists(p, ec) ? std::optional<std::filesystem::path>(p) : std::nullopt;
	}
	return resolve_case_insensitive(lnk_dir, split_windows_components(expanded));
}

bool should_skip_shortcut(const std::string &stem, const std::filesystem::path &target)
{
	const std::string lower_name = to_lower_ascii(stem);
	for (const char *noise : {"uninstall", "desinstalar", "readme", "leiame", "license", "licenca",
			"manual", "help", "ajuda", "changelog", "release notes", "website", "web site"}) {
		if (lower_name.find(noise) != std::string::npos)
			return true;
	}
	const std::string lower_target = to_lower_ascii(target.filename().string());
	if (lower_target.find("unins") != std::string::npos || lower_target == "msiexec.exe")
		return true;
	const std::string ext = to_lower_ascii(target.extension().string());
	return ext != ".exe" && ext != ".bat" && ext != ".cmd";
}

// Minimal self-contained RGBA8 PNG writer (uncompressed deflate blocks).
uint32_t crc32_update(uint32_t crc, const uint8_t *data, size_t len)
{
	crc = ~crc;
	for (size_t i = 0; i < len; ++i) {
		crc ^= data[i];
		for (int bit = 0; bit < 8; ++bit)
			crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
	}
	return ~crc;
}

uint32_t adler32_compute(const uint8_t *data, size_t len)
{
	uint32_t a = 1, b = 0;
	for (size_t i = 0; i < len; ++i) {
		a = (a + data[i]) % 65521u;
		b = (b + a) % 65521u;
	}
	return (b << 16) | a;
}

void append_be32(std::vector<uint8_t> &out, uint32_t v)
{
	out.push_back(uint8_t((v >> 24) & 0xFF));
	out.push_back(uint8_t((v >> 16) & 0xFF));
	out.push_back(uint8_t((v >> 8) & 0xFF));
	out.push_back(uint8_t(v & 0xFF));
}

void append_png_chunk(std::vector<uint8_t> &out, const char type[4], const uint8_t *payload, size_t len)
{
	append_be32(out, uint32_t(len));
	const size_t type_pos = out.size();
	out.insert(out.end(), type, type + 4);
	if (len > 0)
		out.insert(out.end(), payload, payload + len);
	const uint32_t crc = crc32_update(0, out.data() + type_pos, 4 + len);
	append_be32(out, crc);
}

bool write_rgba_png(const std::filesystem::path &dest, const Pixels &pixels)
{
	if (pixels.width == 0 || pixels.height == 0 || pixels.rgba.size() < size_t(pixels.width) * pixels.height * 4)
		return false;

	const size_t stride = size_t(pixels.width) * 4;
	std::vector<uint8_t> raw;
	raw.reserve(size_t(pixels.height) * (1 + stride));
	for (uint32_t y = 0; y < pixels.height; ++y) {
		raw.push_back(0); // filter: None
		const uint8_t *row = pixels.rgba.data() + size_t(y) * stride;
		raw.insert(raw.end(), row, row + stride);
	}

	// Zlib stream with stored (uncompressed) deflate blocks (max 65535 bytes each).
	std::vector<uint8_t> zlib;
	zlib.push_back(0x78);
	zlib.push_back(0x01);
	size_t offset = 0;
	while (offset < raw.size()) {
		const size_t chunk = std::min<size_t>(65535, raw.size() - offset);
		const bool final_block = (offset + chunk) >= raw.size();
		zlib.push_back(final_block ? 0x01 : 0x00);
		const uint16_t len16 = uint16_t(chunk);
		const uint16_t nlen16 = uint16_t(~len16);
		zlib.push_back(uint8_t(len16 & 0xFF));
		zlib.push_back(uint8_t(len16 >> 8));
		zlib.push_back(uint8_t(nlen16 & 0xFF));
		zlib.push_back(uint8_t(nlen16 >> 8));
		zlib.insert(zlib.end(), raw.begin() + std::ptrdiff_t(offset), raw.begin() + std::ptrdiff_t(offset + chunk));
		offset += chunk;
	}
	append_be32(zlib, adler32_compute(raw.data(), raw.size()));

	std::vector<uint8_t> png = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
	uint8_t ihdr[13] = {};
	ihdr[0] = uint8_t((pixels.width >> 24) & 0xFF);
	ihdr[1] = uint8_t((pixels.width >> 16) & 0xFF);
	ihdr[2] = uint8_t((pixels.width >> 8) & 0xFF);
	ihdr[3] = uint8_t(pixels.width & 0xFF);
	ihdr[4] = uint8_t((pixels.height >> 24) & 0xFF);
	ihdr[5] = uint8_t((pixels.height >> 16) & 0xFF);
	ihdr[6] = uint8_t((pixels.height >> 8) & 0xFF);
	ihdr[7] = uint8_t(pixels.height & 0xFF);
	ihdr[8] = 8; // bit depth
	ihdr[9] = 6; // RGBA
	append_png_chunk(png, "IHDR", ihdr, sizeof(ihdr));
	append_png_chunk(png, "IDAT", zlib.data(), zlib.size());
	append_png_chunk(png, "IEND", nullptr, 0);

	std::ofstream out(dest, std::ios::binary | std::ios::trunc);
	if (!out)
		return false;
	out.write(reinterpret_cast<const char *>(png.data()), std::streamsize(png.size()));
	return bool(out);
}

bool save_icon_payload(std::span<const uint8_t> payload, const std::filesystem::path &dest)
{
	static constexpr uint8_t kPngSig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
	if (payload.size() >= sizeof(kPngSig) && std::memcmp(payload.data(), kPngSig, sizeof(kPngSig)) == 0) {
		std::ofstream out(dest, std::ios::binary | std::ios::trunc);
		if (!out)
			return false;
		out.write(reinterpret_cast<const char *>(payload.data()), std::streamsize(payload.size()));
		return bool(out);
	}
	try {
		IconBitmap bmp = decode_icon_dib(payload);
		if (!bmp.has_alpha && bmp.and_mask.size() == size_t(bmp.color.width) * bmp.color.height) {
			for (size_t i = 0; i < bmp.and_mask.size(); ++i)
				bmp.color.rgba[i * 4 + 3] = bmp.and_mask[i] ? 0 : 255;
		}
		return write_rgba_png(dest, bmp.color);
	} catch (...) {
		return false;
	}
}

bool extract_icon_from_ico(std::span<const uint8_t> bytes, const std::filesystem::path &dest)
{
	if (bytes.size() < 6 || read_u16(bytes, 0) != 0 || read_u16(bytes, 2) != 1)
		return false;
	const uint16_t count = read_u16(bytes, 4);
	if (count == 0 || 6 + size_t(count) * 16 > bytes.size())
		return false;

	size_t best_offset = 0;
	size_t best_size = 0;
	uint64_t best_score = 0;
	for (uint16_t i = 0; i < count; ++i) {
		const size_t entry = 6 + size_t(i) * 16;
		const uint32_t w = bytes[entry] == 0 ? 256u : bytes[entry];
		const uint32_t h = bytes[entry + 1] == 0 ? 256u : bytes[entry + 1];
		const uint16_t bpp = read_u16(bytes, entry + 6);
		const uint32_t size = read_u32(bytes, entry + 8);
		const uint32_t offset = read_u32(bytes, entry + 12);
		if (size == 0 || size_t(offset) + size > bytes.size())
			continue;
		const uint64_t score = (uint64_t(w) * h) * 100u + bpp;
		if (score > best_score) {
			best_score = score;
			best_offset = offset;
			best_size = size;
		}
	}
	if (best_size == 0)
		return false;
	return save_icon_payload(bytes.subspan(best_offset, best_size), dest);
}

bool extract_icon_from_pe(std::span<const uint8_t> bytes, int32_t icon_index, const std::filesystem::path &dest)
{
	try {
		PEImage image(bytes);
		const auto resources = image.resources();
		std::vector<PEResource> groups;
		std::map<uint32_t, PEResource> icons;
		for (const auto &res : resources) {
			const auto *type_id = std::get_if<uint32_t>(&res.type);
			if (!type_id)
				continue;
			if (*type_id == 14u) { // RT_GROUP_ICON
				groups.push_back(res);
			} else if (*type_id == 3u) { // RT_ICON
				if (const auto *name_id = std::get_if<uint32_t>(&res.name))
					icons.emplace(*name_id, res);
			}
		}
		if (groups.empty() || icons.empty())
			return false;

		const PEResource *chosen_group = nullptr;
		if (icon_index < 0) {
			const uint32_t wanted = uint32_t(-icon_index);
			for (const auto &g : groups) {
				if (const auto *id = std::get_if<uint32_t>(&g.name); id && *id == wanted) {
					chosen_group = &g;
					break;
				}
			}
		} else if (size_t(icon_index) < groups.size()) {
			chosen_group = &groups[size_t(icon_index)];
		}
		if (!chosen_group)
			chosen_group = &groups.front();

		const auto group_span = image.file_span(chosen_group->data_address, chosen_group->size);
		const auto entries = decode_icon_group(group_span);
		if (entries.empty())
			return false;

		// Prefer the largest / deepest icon in the group (256x256 PNG when present).
		const IconEntry *best = nullptr;
		uint64_t best_score = 0;
		for (const auto &e : entries) {
			if (!icons.count(e.id))
				continue;
			const uint64_t score = (uint64_t(e.width) * e.height) * 100u + e.depth;
			if (score > best_score) {
				best_score = score;
				best = &e;
			}
		}
		if (!best)
			return false;
		const PEResource &icon_res = icons.at(best->id);
		const auto icon_span = image.file_span(icon_res.data_address, icon_res.size);
		return save_icon_payload(icon_span, dest);
	} catch (...) {
		return false;
	}
}

bool extract_icon(const std::filesystem::path &source, int32_t icon_index, const std::filesystem::path &dest)
{
	std::ifstream file(source, std::ios::binary);
	if (!file)
		return false;
	std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
	if (bytes.empty())
		return false;
	const std::string ext = to_lower_ascii(source.extension().string());
	if (ext == ".ico")
		return extract_icon_from_ico(bytes, dest);
	return extract_icon_from_pe(bytes, icon_index, dest);
}

std::string shell_quote_desktop(const std::string &text)
{
	std::string out;
	out.reserve(text.size() + 2);
	out.push_back('"');
	for (char ch : text) {
		if (ch == '"' || ch == '\\' || ch == '$' || ch == '`')
			out.push_back('\\');
		out.push_back(ch);
	}
	out.push_back('"');
	return out;
}

std::string sanitize_desktop_value(const std::string &text)
{
	std::string out;
	out.reserve(text.size());
	for (char ch : text) {
		if (ch != '\n' && ch != '\r')
			out.push_back(ch);
	}
	return out;
}

std::vector<std::string> split_simple_args(const std::string &args)
{
	std::vector<std::string> out;
	std::string cur;
	bool in_quotes = false;
	for (size_t i = 0; i < args.size(); ++i) {
		const char ch = args[i];
		if (ch == '"') {
			in_quotes = !in_quotes;
		} else if (!in_quotes && std::isspace(static_cast<unsigned char>(ch))) {
			if (!cur.empty()) {
				out.push_back(std::move(cur));
				cur.clear();
			}
		} else {
			cur.push_back(ch);
		}
	}
	if (!cur.empty())
		out.push_back(std::move(cur));
	return out;
}

std::filesystem::path xdg_data_home()
{
	if (const char *xdg = std::getenv("XDG_DATA_HOME"); xdg && *xdg == '/')
		return std::filesystem::path(xdg);
	if (const char *home = std::getenv("HOME"); home && *home == '/')
		return std::filesystem::path(home) / ".local" / "share";
	return {};
}

} // namespace

void sync_shortcuts(const std::filesystem::path &prefix)
{
	const std::filesystem::path data_home = xdg_data_home();
	if (data_home.empty())
		return;

	std::error_code ec;
	const std::filesystem::path canon_prefix = std::filesystem::weakly_canonical(prefix, ec);
	const std::filesystem::path root = ec ? prefix : canon_prefix;
	const std::filesystem::path drive_c = root / "drive_c";
	if (!std::filesystem::exists(drive_c, ec))
		return;

	const std::string prefix_hash = fnv1a_hex(root.string()).substr(0, 8);
	const std::string file_prefix = "raven-app-" + prefix_hash + "-";

	const std::filesystem::path apps_dir = data_home / "applications";
	const std::filesystem::path icons_dir = data_home / "icons" / "hicolor" / "256x256" / "apps";
	std::filesystem::create_directories(apps_dir, ec);
	std::filesystem::create_directories(icons_dir, ec);

	// Choose launcher command: prefer Lírio's wrapper if present, else raven binary directly.
	std::string launcher_bin;
	if (std::filesystem::exists("/System/Binaries/raven-lirio-open", ec)) {
		launcher_bin = "/System/Binaries/raven-lirio-open";
	} else {
		const std::filesystem::path self = std::filesystem::read_symlink("/proc/self/exe", ec);
		const std::filesystem::path raven_bin = self.parent_path() / "raven";
		launcher_bin = shell_quote_desktop(raven_bin.string())
			+ " --run-process --execution=native --desktop=wayland";
	}

	// Collect all Desktop & Start Menu directories inside drive_c.
	std::vector<std::pair<std::filesystem::path, std::string>> scan_dirs;
	const std::string fallback_user = std::getenv("USER") ? std::getenv("USER") : "user";
	if (const auto pd = resolve_case_insensitive(drive_c, {"ProgramData", "Microsoft", "Windows", "Start Menu", "Programs"}))
		scan_dirs.emplace_back(*pd, fallback_user);
	if (const auto users = resolve_case_insensitive(drive_c, {"Users"})) {
		for (const auto &entry : std::filesystem::directory_iterator(*users, ec)) {
			if (!entry.is_directory(ec))
				continue;
			const std::string uname = entry.path().filename().string();
			if (const auto desk = resolve_case_insensitive(entry.path(), {"Desktop"}))
				scan_dirs.emplace_back(*desk, uname);
			if (const auto sm = resolve_case_insensitive(entry.path(), {"AppData", "Roaming", "Microsoft", "Windows", "Start Menu", "Programs"}))
				scan_dirs.emplace_back(*sm, uname);
		}
	}

	std::set<std::string> active_files;
	std::set<std::string> seen_hashes;

	for (const auto &[dir, uname] : scan_dirs) {
		for (auto it = std::filesystem::recursive_directory_iterator(dir, ec);
			!ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
			if (!it->is_regular_file(ec))
				continue;
			const std::filesystem::path lnk_path = it->path();
			if (to_lower_ascii(lnk_path.extension().string()) != ".lnk")
				continue;

			std::ifstream input(lnk_path, std::ios::binary);
			if (!input)
				continue;
			std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
			const auto parsed = parse_lnk(bytes);
			if (!parsed)
				continue;

			std::optional<std::filesystem::path> target;
			if (!parsed->target_path.empty())
				target = resolve_windows_path(drive_c, lnk_path.parent_path(), parsed->target_path, uname);
			if (!target && !parsed->relative_path.empty())
				target = resolve_windows_path(drive_c, lnk_path.parent_path(), parsed->relative_path, uname);
			if (!target)
				continue;

			const std::string name = sanitize_desktop_value(lnk_path.stem().string());
			if (name.empty() || should_skip_shortcut(name, *target))
				continue;

			const std::string dedup_key = to_lower_ascii(target->string()) + "|" + parsed->arguments;
			const std::string entry_hash = fnv1a_hex(dedup_key).substr(0, 12);
			if (!seen_hashes.insert(entry_hash).second)
				continue;

			const std::string app_id = file_prefix + entry_hash;
			const std::string desktop_name = app_id + ".desktop";
			active_files.insert(desktop_name);

			// Extract icon if not already cached (or if icon source is newer).
			const std::string icon_name = "raven-" + prefix_hash + "-" + entry_hash;
			const std::filesystem::path icon_dest = icons_dir / (icon_name + ".png");
			std::filesystem::path icon_source = *target;
			if (!parsed->icon_location.empty()) {
				if (const auto resolved_icon = resolve_windows_path(drive_c, lnk_path.parent_path(), parsed->icon_location, uname))
					icon_source = *resolved_icon;
			}
			bool has_icon = std::filesystem::exists(icon_dest, ec);
			if (!has_icon || std::filesystem::last_write_time(icon_source, ec) > std::filesystem::last_write_time(icon_dest, ec))
				has_icon = extract_icon(icon_source, parsed->icon_index, icon_dest);

			std::string exec = "env RAVEN_PREFIX=" + shell_quote_desktop(root.string())
				+ " RAVEN_APP_ID=" + shell_quote_desktop(app_id)
				+ " " + launcher_bin + " " + shell_quote_desktop(target->string());
			const auto extra_args = split_simple_args(parsed->arguments);
			if (!extra_args.empty()) {
				exec += " --";
				for (const std::string &arg : extra_args)
					exec += " " + shell_quote_desktop(arg);
			}

			std::ostringstream content;
			content << "[Desktop Entry]\n"
				<< "Type=Application\n"
				<< "Name=" << name << "\n";
			if (!parsed->description.empty())
				content << "Comment=" << sanitize_desktop_value(parsed->description) << "\n";
			content << "Exec=" << exec << "\n"
				<< "Icon=" << (has_icon ? icon_name : std::string("application-x-executable")) << "\n"
				<< "StartupWMClass=" << app_id << "\n"
				<< "Categories=X-Raven;\n"
				<< "Terminal=false\n"
				<< "StartupNotify=true\n"
				<< "X-Raven-Prefix=" << sanitize_desktop_value(root.string()) << "\n";

			const std::string desired = content.str();
			const std::filesystem::path desktop_path = apps_dir / desktop_name;
			bool unchanged = false;
			if (std::ifstream existing(desktop_path); existing) {
				std::string current((std::istreambuf_iterator<char>(existing)), std::istreambuf_iterator<char>());
				unchanged = (current == desired);
			}
			if (!unchanged) {
				std::ofstream out(desktop_path, std::ios::binary | std::ios::trunc);
				out << desired;
			}
		}
	}

	// Prune stale shortcuts from this prefix whose .lnk was removed (e.g. uninstalled).
	for (const auto &entry : std::filesystem::directory_iterator(apps_dir, ec)) {
		const std::string fname = entry.path().filename().string();
		if (fname.rfind(file_prefix, 0) == 0 && fname.ends_with(".desktop") && !active_files.count(fname))
			std::filesystem::remove(entry.path(), ec);
	}
}

} // namespace raven
