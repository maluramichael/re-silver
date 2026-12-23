#include "mods_tab.h"

#include <algorithm>

#include "core/file.h"

namespace silver::launcher {
namespace {

constexpr size_t kMaxConflictLines = 6;

// mod.ini ist meist ASCII oder UTF-8; für die Anzeige als UTF-8 lesen. Was kein UTF-8 ist (ein Ordnerpfad vor
// Windows 10 1903), kommt aus der ANSI-Codepage.
std::wstring wide(const std::string& s) {
    if (s.empty()) return std::wstring();
    UINT cp = CP_UTF8;
    int n = MultiByteToWideChar(cp, MB_ERR_INVALID_CHARS, s.data(), int(s.size()), nullptr, 0);
    if (n <= 0) n = MultiByteToWideChar(cp = CP_ACP, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring out(size_t(std::max(n, 0)), L'\0');
    if (n > 0) MultiByteToWideChar(cp, 0, s.data(), int(s.size()), &out[0], n);
    return out;
}

std::wstring status_text(const mods::ModInfo& m) {
    if (!m.participates) return L"Not loadable";
    if (m.script.empty()) return L"Data";
    return m.script_ok ? L"Lua" : L"Script problem";
}

bool shows_problem(const mods::ModInfo& m) {
    return !m.participates || (!m.script.empty() && !m.script_ok);
}

void set_cell(HWND list, int row, int column, const std::wstring& text) {
    std::wstring copy = text;
    LVITEMW item = {};
    item.iSubItem = column;
    item.pszText = &copy[0];
    SendMessageW(list, LVM_SETITEMTEXTW, WPARAM(row), reinterpret_cast<LPARAM>(&item));
}

}  // namespace

int ModsTab::px(int v) const {
    return MulDiv(v, dpi_, 96);
}

HWND ModsTab::add(const Control& c) {
    HWND window = CreateWindowExW(0, c.cls, c.text, WS_CHILD | c.style, px(c.x), px(c.y), px(c.w), px(c.h), parent_,
                                  reinterpret_cast<HMENU>(INT_PTR(c.id)), nullptr, nullptr);
    SendMessageW(window, WM_SETFONT, WPARAM(font_), TRUE);
    controls_.push_back(window);
    return window;
}

void ModsTab::add_columns() {
    const struct {
        const wchar_t* title;
        int width;
    } columns[] = {{L"Mod", 190}, {L"Version", 60}, {L"Author", 100}, {L"Type", 105}};
    for (int i = 0; i < 4; ++i) {
        std::wstring title = columns[i].title;
        LVCOLUMNW col = {};
        col.mask = LVCF_TEXT | LVCF_WIDTH;
        col.pszText = &title[0];
        col.cx = px(columns[i].width);
        SendMessageW(list_, LVM_INSERTCOLUMNW, WPARAM(i), reinterpret_cast<LPARAM>(&col));
    }
}

std::vector<HWND> ModsTab::create(HWND parent, HFONT font, int dpi) {
    parent_ = parent;
    font_ = font;
    dpi_ = dpi;
    dir_ = mods::default_mods_dir();
    add({L"STATIC", L"", 0, 12, 8, 478, 16, IDC_MODS_FOLDER});
    list_ = add({WC_LISTVIEWW, L"", LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | WS_BORDER | WS_TABSTOP, 12, 28,
                 478, 176, IDC_MODS_LIST});
    ListView_SetExtendedListViewStyle(list_, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT);
    add_columns();
    up_ = add({L"BUTTON", L"Move up", BS_PUSHBUTTON | WS_TABSTOP, 12, 210, 84, 22, IDC_MODS_UP});
    down_ = add({L"BUTTON", L"Move down", BS_PUSHBUTTON | WS_TABSTOP, 102, 210, 84, 22, IDC_MODS_DOWN});
    add({L"BUTTON", L"Reload", BS_PUSHBUTTON | WS_TABSTOP, 192, 210, 84, 22, IDC_MODS_REFRESH});
    add({L"STATIC", L"", 0, 12, 240, 478, 64, IDC_MODS_DETAILS});
    add({L"STATIC", L"Conflicts (two ticked mods with the same file, the upper one wins):", 0, 12, 310, 478, 16,
         IDC_MODS_HINT});
    add({L"STATIC", L"", 0, 12, 328, 478, 92, IDC_MODS_CONFLICTS});
    return controls_;
}

void ModsTab::reload() {
    mods_ = mods::scan_mods(dir_);
    SetDlgItemTextW(parent_, IDC_MODS_FOLDER, (L"Mods folder: " + wide(dir_)).c_str());
    populate(mods_.empty() ? -1 : 0);
}

void ModsTab::populate(int select) {
    populating_ = true;
    ListView_DeleteAllItems(list_);
    for (size_t i = 0; i < mods_.size(); ++i) {
        const mods::ModInfo& m = mods_[i];
        std::wstring name = wide(m.name);
        LVITEMW item = {};
        item.mask = LVIF_TEXT;
        item.iItem = int(i);
        item.pszText = &name[0];
        SendMessageW(list_, LVM_INSERTITEMW, 0, reinterpret_cast<LPARAM>(&item));
        set_cell(list_, int(i), 1, wide(m.version));
        set_cell(list_, int(i), 2, wide(m.author));
        set_cell(list_, int(i), 3, status_text(m));
        ListView_SetCheckState(list_, int(i), m.enabled ? TRUE : FALSE);
    }
    populating_ = false;
    if (select >= 0 && size_t(select) < mods_.size())
        ListView_SetItemState(list_, select, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
    show_details();
    show_conflicts();
}

int ModsTab::selected() const {
    return ListView_GetNextItem(list_, -1, LVNI_SELECTED);
}

void ModsTab::show_details() {
    const int index = selected();
    std::wstring text;
    if (index >= 0 && size_t(index) < mods_.size()) {
        const mods::ModInfo& m = mods_[size_t(index)];
        text = wide(m.name);
        if (!m.version.empty()) text += L" " + wide(m.version);
        if (!m.author.empty()) text += L", by " + wide(m.author);
        if (!m.description.empty()) text += L"\r\n" + wide(m.description);
        if (!m.note.empty()) text += L"\r\nNote: " + wide(m.note);
        if (!m.has_ini) text += L"\r\n(no mod.ini in this folder)";
    } else if (mods_.empty()) {
        text = L"No mods found. Put mod folders (see docs/modding.md) into the folder above and press Reload.";
    }
    SetDlgItemTextW(parent_, IDC_MODS_DETAILS, text.c_str());
}

void ModsTab::show_conflicts() {
    std::wstring text;
    if (original_) {
        text = L"Original mode is on (Game tab): no mods are loaded, the list does not apply.";
    } else {
        const std::shared_ptr<const mods::ModSet> set = mods::ModSet::build(dir_, mods::to_lines(mods_));
        const std::vector<mods::ModConflict>& list = set->conflicts();
        for (size_t i = 0; i < list.size() && i < kMaxConflictLines; ++i)
            text += wide(list[i].file + ": " + list[i].winner + " wins over " + list[i].loser) + L"\r\n";
        if (list.size() > kMaxConflictLines)
            text += L"... and " + std::to_wstring(list.size() - kMaxConflictLines) + L" more\r\n";
        if (list.empty()) text = L"None.";
    }
    SetDlgItemTextW(parent_, IDC_MODS_CONFLICTS, text.c_str());
}

void ModsTab::changed(int index) {
    if (index < 0 || size_t(index) >= mods_.size()) return;
    mods_[size_t(index)].enabled = ListView_GetCheckState(list_, index) != 0;
    show_conflicts();
}

void ModsTab::set_original_mode(bool original) {
    original_ = original;
    for (HWND c : {list_, up_, down_}) EnableWindow(c, original ? FALSE : TRUE);
    InvalidateRect(list_, nullptr, TRUE);
    show_conflicts();
}

bool ModsTab::on_command(int id) {
    if (id != IDC_MODS_UP && id != IDC_MODS_DOWN && id != IDC_MODS_REFRESH) return false;
    if (id == IDC_MODS_REFRESH) {
        reload();
        return true;
    }
    const int index = selected();
    if (original_ || index < 0) return true;
    populate(int(mods::move_mod(mods_, size_t(index), id == IDC_MODS_UP ? -1 : 1)));
    return true;
}

LRESULT ModsTab::on_notify(LPARAM lp) {
    const NMHDR* h = reinterpret_cast<const NMHDR*>(lp);
    if (h->idFrom != IDC_MODS_LIST) return 0;
    if (h->code == LVN_ITEMCHANGED) {
        const NMLISTVIEW* nm = reinterpret_cast<const NMLISTVIEW*>(lp);
        if (populating_ || !(nm->uChanged & LVIF_STATE)) return 0;
        if ((nm->uOldState ^ nm->uNewState) & LVIS_STATEIMAGEMASK) changed(nm->iItem);
        if ((nm->uNewState & LVIS_SELECTED) && !(nm->uOldState & LVIS_SELECTED)) show_details();
        return 0;
    }
    if (h->code == NM_CUSTOMDRAW) {
        NMLVCUSTOMDRAW* cd = reinterpret_cast<NMLVCUSTOMDRAW*>(lp);
        if (cd->nmcd.dwDrawStage == CDDS_PREPAINT) return CDRF_NOTIFYITEMDRAW;
        const size_t row = size_t(cd->nmcd.dwItemSpec);
        if (cd->nmcd.dwDrawStage != CDDS_ITEMPREPAINT || row >= mods_.size()) return CDRF_DODEFAULT;
        if (original_) {
            cd->clrText = GetSysColor(COLOR_GRAYTEXT);  // Original-Modus: die Liste gilt nicht
            return CDRF_NEWFONT;
        }
        if (shows_problem(mods_[row])) {
            cd->clrText = RGB(190, 0, 0);
            return CDRF_NEWFONT;
        }
    }
    return CDRF_DODEFAULT;
}

bool ModsTab::save() const {
    const std::string order = path_join(dir_, mods::kLoadOrderFile);
    if (mods_.empty() && !file_exists(order)) return true;
    return mods::save_load_order(dir_, mods_);
}

}  // namespace silver::launcher
