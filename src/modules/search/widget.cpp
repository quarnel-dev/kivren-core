#include "engine/dowde/uiBindings.hpp"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <cstddef>
#include "engine/dowde/buildCheck.hpp"
#include "modules/catalogue/mapList.hpp"
#include "modules/search/filter.hpp"
#include "modules/search/widget.hpp"

namespace kivren::search {

using catalogue::Count;
using catalogue::EngineVector;
using catalogue::kMaxRecords;
using catalogue::kRecordBytes;
using catalogue::Log;

namespace {

// ABI bridge only for the two small callback objects used by the stock UI.
// MSVC stores the inline function object pointer at byte 0x38. The callback
// arguments are references, as in the game's own OnEditTextChanged adapter.
struct FunctionObject;

struct FunctionVtable {
    FunctionObject* (*copy)(const FunctionObject*, void*);
    FunctionObject* (*move)(FunctionObject*, void*);
    void (*invoke)(FunctionObject*, void* const*, const wchar_t* const*, const bool*);
    const void* (*type)(const FunctionObject*);
    void (*drop)(FunctionObject*, bool);
    const void* (*target)(const FunctionObject*);
};

struct FunctionObject {
    const FunctionVtable* vtable;
};

struct NativeFunction {
    FunctionObject object;
    BYTE storage[48]{};
    const FunctionObject* active = &object;
};
static_assert(offsetof(NativeFunction, active) == 0x38);

using OnePtr = void (*)(void*);
using PtrFn = void* (*)(void*);
using LookupFn = void* (*)(void*, const char*);
using IndexFn = long (*)(void*);
using ItemDataFn = long (*)(void*, long);
using SelectFn = void (*)(void*, long);
using MakeLocFn = void* (*)(void*, const wchar_t*);
using AddItemFn = long (*)(void*, const char*, const void*, long, bool);
using BindRawFn = void (*)(void*, void*);
using BindTextFn = void (*)(void*, const NativeFunction*);
using SetVisibleFn = void (*)(void*, bool);
using SetTextFn = void (*)(void*, const wchar_t*);
using RefreshFn = void (*)(void*, const void*);

BYTE* uiImage;
BYTE* image;
DWORD uiThread;
alignas(16) BYTE textProxy[4096]{};
bool editConstructed;
alignas(16) BYTE clearProxy[4096]{};
bool clearConstructed;
void* searchOwner;
void* searchWidget;
bool updatingSearch;
size_t originalRows;
long rowId[kMaxRecords];
wchar_t queryText[81]{};

template <class T> T Ui(const char* exportName) {
    return reinterpret_cast<T>(GetProcAddress(reinterpret_cast<HMODULE>(uiImage), exportName));
}

template <class T> T GameImport(uintptr_t rva) {
    T function;
    std::memcpy(&function, image + rva, sizeof(function));

    return function;
}

PtrFn getWidget;
PtrFn getParent;
LookupFn findChild;
OnePtr constructEdit;
OnePtr destroyEdit;
BindRawFn bindEdit;
BindTextFn bindTextChanged;
BindTextFn bindClicked;
OnePtr constructClear, destroyClear;
SetTextFn setEditText;
SetVisibleFn setVisible;
OnePtr constructHint, destroyHint;
OnePtr deleteRows;
IndexFn getRowCount, getSelected;
ItemDataFn getRowData;
SelectFn selectRow;
MakeLocFn makeLoc;
OnePtr destroyLoc;
AddItemFn addRow;
bool searchArmed;

void PublishSelection(BYTE* owner, const void* record) {
    void* fn = nullptr;
    std::memcpy(&fn, owner + 0x1370, sizeof(fn));

    if (!fn)
        return;

    if (!record) {
        const auto* vtable = *static_cast<const uintptr_t* const*>(fn);
        reinterpret_cast<void (*)(void*, const void* const*)>(vtable[2])(fn, &record);
        return;
    }

    alignas(16) BYTE copy[kRecordBytes]{};
    catalogue::CopyRecord(copy, record);
    record = copy;
    const auto* vtable = *static_cast<const uintptr_t* const*>(fn);
    reinterpret_cast<void (*)(void*, const void* const*)>(vtable[2])(fn, &record);
    catalogue::DestroyRecord(copy);
}

// Rebuild only the visible rows. Row data remains the original catalogue ID,
// so a filtered row still selects the correct map and updates its details.
void ApplyFilter(const wchar_t* query) {
    if (!searchOwner || !searchWidget || !editConstructed || updatingSearch ||
        GetCurrentThreadId() != uiThread || getWidget(textProxy) != searchWidget)
        return;

    auto* owner = static_cast<BYTE*>(searchOwner);
    auto* list = owner + 0x2a0;

    if (!getWidget(list) || owner[0x13f8] || !owner[0x13f9])
        return;

    auto* catalogue = reinterpret_cast<const EngineVector*>(owner + 0x1320);

    size_t count = 0;

    if (!Count(*catalogue, count) || count != originalRows)
        return;

    for (size_t i = 0; i < originalRows; ++i)
        if (rowId[i] < 0 || static_cast<size_t>(rowId[i]) >= count)
            return;

    // Cap the copied query at 80 wide characters; the 81st slot is for the terminator.
    size_t chars = 0;

    while (chars < 80 && query[chars])
        ++chars;
    wchar_t current[81]{};
    std::memcpy(current, query, chars * sizeof(wchar_t));

    if (!std::wcscmp(current, queryText))
        return;

    std::memcpy(queryText, current, sizeof(current));

    const long selectedRow = getSelected(list);
    const long selectedId =
        selectedRow < 0 || selectedRow >= getRowCount(list) ? -1 : getRowData(list, selectedRow);

    updatingSearch = true;
    owner[0x13f8] = 1; // same selection-notification gate as stock rebuild
    deleteRows(list);
    long selectedNewRow = -1;
    const void* selectedRecord = nullptr;
    size_t visible = 0;

    for (size_t i = 0; i < originalRows; ++i) {
        const auto id = rowId[i];
        const BYTE* rec = reinterpret_cast<const BYTE*>(catalogue->begin +
                                                        static_cast<size_t>(id) * kRecordBytes);
        const auto* title = reinterpret_cast<const wchar_t*>(rec + 0x30);

        if (!Matches(title, current))
            continue;
        alignas(16) BYTE localized[64]{};
        const auto* label = makeLoc(localized, title);
        addRow(list, reinterpret_cast<const char*>(rec + 0x1484), label, id, false);
        destroyLoc(localized);

        if (id == selectedId) {
            selectedNewRow = static_cast<long>(visible);
            selectedRecord = rec;
        }
        ++visible;
    }

    if (selectedNewRow >= 0)
        selectRow(list, selectedNewRow);
    // DeleteAllItems already clears the list selection. Publish nullptr, as the
    // stock empty-catalogue path does, rather than passing an invalid row ID.
    const auto* vtable = *reinterpret_cast<const uintptr_t* const*>(owner);
    reinterpret_cast<void (*)(void*, bool)>(vtable[1])(owner, true);
    owner[0x13f8] = 0;
    PublishSelection(owner, selectedRecord);
    Log("filtered", visible);
    updatingSearch = false;
}

FunctionObject* CopyInline(const FunctionObject* source, void* dest) {
    return static_cast<FunctionObject*>(std::memcpy(dest, source, sizeof(*source)));
}

FunctionObject* MoveInline(FunctionObject* source, void* dest) {
    return CopyInline(source, dest);
}

void SetSearchChrome(bool hasText) {
    if (GetCurrentThreadId() != uiThread || !editConstructed || !searchWidget ||
        getWidget(textProxy) != searchWidget)
        return;

    auto* parent = getParent(searchWidget);

    if (!parent)
        return;

    if (auto* hint = findChild(parent, "artKivrenSearchHint")) {
        alignas(16) BYTE hintProxy[4096]{};
        constructHint(hintProxy);
        bindEdit(hintProxy, hint);

        if (getWidget(hintProxy) == hint)
            setVisible(hintProxy, !hasText);
        destroyHint(hintProxy);
    }

    auto* clear = findChild(parent, "btnKivrenClearSearch");

    if (clear && clearConstructed && getWidget(clearProxy) == clear)
        setVisible(clearProxy, hasText);
}

void TextChanged(FunctionObject*, void* const* proxy, const wchar_t* const* text, const bool*) {
    if (!proxy || *proxy != textProxy || !text || !*text)
        return;

    SetSearchChrome(**text != 0);
    ApplyFilter(*text);
}

const void* NoType(const FunctionObject*) {
    return nullptr;
}

void DropInline(FunctionObject*, bool) {}
const void* CallbackTarget(const FunctionObject* self) {
    return self;
}

const FunctionVtable callback = {CopyInline, MoveInline, TextChanged,
                                 NoType,     DropInline, CallbackTarget};
void ClearClicked(FunctionObject*, void* const* proxy) {
    if (!proxy || *proxy != clearProxy || !editConstructed || getWidget(textProxy) != searchWidget)
        return;

    setEditText(textProxy, L"");
    SetSearchChrome(false);
    ApplyFilter(L"");
}

const FunctionVtable clearCallback = {
    CopyInline, MoveInline, reinterpret_cast<decltype(FunctionVtable::invoke)>(&ClearClicked),
    NoType,     DropInline, CallbackTarget};

} // namespace

bool ResolveSearchUi(BYTE* gameImage, DWORD ownerThread) {
    constexpr BYTE lookupCall[] = {0xe8, 0x8e, 0xae, 0xf9, 0xff};

    image = gameImage;
    uiThread = ownerThread;
    uiImage = reinterpret_cast<BYTE*>(GetModuleHandleW(L"UserInterface.dll"));
    // The edit callback and widget lookup must match the verified UI build.
    if (!engine::dowde::Matches(uiImage, 0x6B112A76, 0x230000))
        return false;

    const BYTE* lookup = uiImage + 0x4f93;
    // 0x4f93 is the Widget lookup called by WidgetProxy::DoBind. Verify
    // the export's matching implementation before using the internal thunk.
    const BYTE* implementation = uiImage + 0x6a0d0;

    if (std::memcmp(implementation + 0x30, lookupCall, sizeof(lookupCall)) || lookup[0] != 0xe9)
        return false;

    getWidget = Ui<PtrFn>(kivren::engine::dowde::exports::getWidgetWidgetProxy);
    getParent = Ui<PtrFn>(kivren::engine::dowde::exports::getParentWidget);
    findChild = reinterpret_cast<LookupFn>(const_cast<BYTE*>(lookup));

    constructEdit = Ui<OnePtr>(kivren::engine::dowde::exports::constructEditText);
    destroyEdit = Ui<OnePtr>(kivren::engine::dowde::exports::destroyEditText);
    bindEdit = Ui<BindRawFn>(kivren::engine::dowde::exports::bindRawWidget);
    bindTextChanged = Ui<BindTextFn>(kivren::engine::dowde::exports::bindEditTextChangedEditText);

    setVisible = Ui<SetVisibleFn>(kivren::engine::dowde::exports::setVisibleWidgetProxy);

    constructHint = Ui<OnePtr>(kivren::engine::dowde::exports::constructArtLabel);
    destroyHint = Ui<OnePtr>(kivren::engine::dowde::exports::destroyArtLabel);
    constructClear = Ui<OnePtr>(kivren::engine::dowde::exports::constructButton);
    destroyClear = Ui<OnePtr>(kivren::engine::dowde::exports::destroyButton);
    bindClicked = Ui<BindTextFn>(kivren::engine::dowde::exports::bindButtonClickedButton);
    setEditText = Ui<SetTextFn>(kivren::engine::dowde::exports::setTextEditText);

    deleteRows = Ui<OnePtr>(kivren::engine::dowde::exports::deleteAllItemsTextListBox);
    getRowCount = Ui<IndexFn>(kivren::engine::dowde::exports::getItemCountTextListBox);
    getSelected = Ui<IndexFn>(kivren::engine::dowde::exports::getSelectedIndexTextListBox);
    getRowData = Ui<ItemDataFn>(kivren::engine::dowde::exports::getItemDataTextListBox);
    selectRow = Ui<SelectFn>(kivren::engine::dowde::exports::selectItemTextListBox);
    addRow = Ui<AddItemFn>(kivren::engine::dowde::exports::addItemTextListBox);

    makeLoc = GameImport<MakeLocFn>(0x1323ca0);
    destroyLoc = GameImport<OnePtr>(0x1323cd8);

    return getWidget && getParent && constructEdit && destroyEdit && bindEdit && bindTextChanged &&
           constructClear && destroyClear && bindClicked && setEditText && deleteRows &&
           getRowCount && getSelected && getRowData && selectRow && makeLoc && destroyLoc &&
           addRow && setVisible && constructHint && destroyHint;
}

// Bind only after the stock list is populated and the mod opts in with the search edit widget.
// The catalogue and search are separate paths; a missing field skips the search binding.
void AttachSearch(void* state) {
    if (!searchArmed)
        return;

    auto* owner = static_cast<BYTE*>(state);
    auto* list = owner + 0x2a0;
    auto* widget = getWidget(list);

    if (!widget)
        return;

    auto* parent = getParent(widget);
    auto* edit = parent ? findChild(parent, "editKivrenMapSearch") : nullptr;

    if (!edit) {
        Log("field_missing");
        return;
    }

    size_t count = 0;
    const long rows = getRowCount(list);
    auto* cat = reinterpret_cast<const EngineVector*>(owner + 0x1320);

    if (!Count(*cat, count) || rows < 1 || static_cast<size_t>(rows) != count) {
        Log("list_not_ready");
        return;
    }

    for (long i = 0; i < rows; ++i) {
        rowId[i] = getRowData(list, i);

        if (rowId[i] < 0 || static_cast<size_t>(rowId[i]) >= count)
            return;
    }

    updatingSearch = true;

    if (editConstructed && getWidget(textProxy) != edit) {
        destroyEdit(textProxy);
        editConstructed = false;
    }

    if (!editConstructed) {
        constructEdit(textProxy);
        editConstructed = true;
        bindEdit(textProxy, edit);
        const NativeFunction native{FunctionObject{&callback}};
        bindTextChanged(textProxy, &native);
    }

    auto* clear = findChild(parent, "btnKivrenClearSearch");

    if (clearConstructed && getWidget(clearProxy) != clear) {
        destroyClear(clearProxy);
        clearConstructed = false;
    }

    if (!clearConstructed && clear) {
        constructClear(clearProxy);
        clearConstructed = true;
        bindEdit(clearProxy, clear);
        const NativeFunction native{FunctionObject{&clearCallback}};
        bindClicked(clearProxy, &native);
    }

    searchWidget = edit;
    searchOwner = owner;
    originalRows = count;
    queryText[0] = 0;
    setEditText(textProxy, L"");
    updatingSearch = false;
    SetSearchChrome(false);
    Log("search_bound", count);
}

void SetSearchArmed(bool enabled) {
    searchArmed = enabled;
}

bool ReleaseSearchWidgets() {
    if (!HasSearchBindings())
        return true;

    if (GetCurrentThreadId() != uiThread || updatingSearch)
        return false;

    // These are the same proxy destructors used when the widget changes.
    // Run before the frontend destroys its widgets and callback subscriptions.
    if (clearConstructed) {
        destroyClear(clearProxy);
        clearConstructed = false;
    }

    if (editConstructed) {
        destroyEdit(textProxy);
        editConstructed = false;
    }

    searchWidget = nullptr;
    searchOwner = nullptr;
    originalRows = 0;
    queryText[0] = 0;
    return true;
}

bool HasSearchBindings() {
    // The widgets can retain callback tables in this DLL. Disabling future
    // attachments alone does not remove callbacks already installed.
    return editConstructed || clearConstructed;
}

} // namespace kivren::search
