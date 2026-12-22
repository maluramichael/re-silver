#include "ui/ui_assets.h"

#include <cctype>

#include "assets/game_data.h"
#include "core/file.h"

namespace silver::ui {

bool equals_nocase(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (std::toupper(static_cast<unsigned char>(a[i])) != std::toupper(static_cast<unsigned char>(b[i])))
            return false;
    return true;
}

UiStrings::UiStrings(const Dialog& global) {
    for (const DialogReply& r : global.replies) texts_[r.name] = r.text;
}

std::string UiStrings::get(const std::string& key) const {
    auto it = texts_.find(key);
    return it == texts_.end() ? key : it->second;
}

UiAssets::UiAssets(const GameData& data) : data_(data), lang_(game_language(data)) {
    std::vector<uint8_t> pal = read_file(data.fixed_palette());
    fixed_ = parse_palette({pal.data(), pal.size()});
    std::string opt = data.root_path("options.pal");
    if (file_exists(opt)) {
        std::vector<uint8_t> o = read_file(opt);
        options_ = parse_palette({o.data(), o.size()});
    } else {
        options_ = fixed_;
    }
    std::vector<uint8_t> eng = read_file(data.path("levels/global/global/global.eng"));
    strings_ = UiStrings(parse_dialog({eng.data(), eng.size()}));
}

const SpriteSet& UiAssets::sprites(const std::string& name) const {
    std::unique_ptr<SpriteSet>& s = sprites_[name];
    if (!s) s.reset(new SpriteSet(read_file(data_.path("sprites/" + name + ".spr")), name));
    return *s;
}

const Font& UiAssets::font(const std::string& name) const {
    std::unique_ptr<Font>& f = fonts_[name];
    if (!f) {
        f.reset(new Font(Font::for_sheet(sprites(name))));
        if (lang_ == Lang::Russian) f->add_latin_uv();
    }
    return *f;
}

const Palette& UiAssets::text_palette(TextColor c) const {
    std::unique_ptr<Palette>& p = text_palettes_[int(c)];
    if (!p) p.reset(new Palette(ui::text_palette(fixed_, c)));
    return *p;
}

}  // namespace silver::ui
