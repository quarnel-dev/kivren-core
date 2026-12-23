// SPDX-License-Identifier: MPL-2.0

#pragma once

namespace kivren::engine::dowde::exports {

inline constexpr char getWidgetWidgetProxy[] = "?GetWidget@WidgetProxy@UI@@QEAAPEAVWidget@2@XZ";
inline constexpr char getParentWidget[] = "?GetParent@Widget@UI@@QEAAPEAV12@XZ";

inline constexpr char constructEditText[] = "??0EditText@UI@@QEAA@XZ";
inline constexpr char destroyEditText[] = "??1EditText@UI@@UEAA@XZ";
inline constexpr char bindRawWidget[] = "?Bind@WidgetProxy@UI@@QEAAXPEAVWidget@2@@Z";
inline constexpr char bindEditTextChangedEditText[] =
    "?BindEditTextChanged@EditText@UI@@QEAAXAEBV?$function@$$A6AXPEBVEditText@UI@@PEB_W_N@Z@std@@@"
    "Z";
inline constexpr char bindEditTextBeginCapture[] = "?BindEditTextBeginCapture@EditText@UI@@QEAAXAEBV?$function@$$A6AXPEBVEditText@UI@@@Z@std@@@Z";
inline constexpr char bindEditTextComplete[] = "?BindEditTextComplete@EditText@UI@@QEAAXAEBV?$function@$$A6AXPEBVEditText@UI@@_NPEB_W@Z@std@@@Z";
inline constexpr char setVisibleWidgetProxy[] = "?SetVisible@WidgetProxy@UI@@UEAAX_N@Z";

inline constexpr char constructArtLabel[] = "??0ArtLabel@UI@@QEAA@XZ";
inline constexpr char destroyArtLabel[] = "??1ArtLabel@UI@@UEAA@XZ";
inline constexpr char constructButton[] = "??0Button@UI@@QEAA@XZ";
inline constexpr char destroyButton[] = "??1Button@UI@@UEAA@XZ";
inline constexpr char bindButtonClickedButton[] =
    "?BindButtonClicked@Button@UI@@QEAAXAEBV?$function@$$A6AXPEBVButton@UI@@@Z@std@@@Z";
inline constexpr char setTextEditText[] = "?SetText@EditText@UI@@QEAAXPEB_W@Z";

inline constexpr char constructTextComboBox[] =
    "??0TextComboBox@UI@@QEAA@XZ";
inline constexpr char destroyTextComboBox[] =
    "??1TextComboBox@UI@@UEAA@XZ";
inline constexpr char getTextListBoxTextComboBox[] =
    "?GetTextListBox@TextComboBox@UI@@QEAAPEAVTextListBox@2@XZ";
inline constexpr char bindSelectionTextListBox[] =
    "?BindListBoxSelChanged@TextListBox@UI@@QEAAXAEBV?$function@$$A6AXPEBVTextListBox@UI@@J@Z@std@@@Z";

inline constexpr char deleteAllItemsTextListBox[] = "?DeleteAllItems@TextListBox@UI@@QEAAXXZ";
inline constexpr char getItemCountTextListBox[] = "?GetItemCount@TextListBox@UI@@QEBAJXZ";
inline constexpr char getSelectedIndexTextListBox[] = "?GetSelectedIndex@TextListBox@UI@@QEBAJXZ";
inline constexpr char getItemDataTextListBox[] = "?GetItemData@TextListBox@UI@@QEBAJJ@Z";
inline constexpr char selectItemTextListBox[] = "?SelectItem@TextListBox@UI@@QEAAXJ@Z";
inline constexpr char addItemTextListBox[] =
    "?AddItem@TextListBox@UI@@QEAAJPEBDAEBVLocString@@J_N@Z";

inline constexpr char activateScreenByName[] =
    "?ActivateScreen@ScreenManager@UI@@QEAAXPEBDW4ScreenActivationType@12@@Z";
inline constexpr char drawScreenManager[] = "?Draw@ScreenManager@UI@@QEAAXXZ";
inline constexpr char getCurrentScreenScreenManager[] =
    "?GetCurrentScreen@ScreenManager@UI@@QEAAPEAVScreen@2@XZ";
inline constexpr char getNameScreen[] = "?GetName@Screen@UI@@QEBAPEBDXZ";
inline constexpr char getNameWidget[] = "?GetName@Widget@UI@@QEBAPEBDXZ";
inline constexpr char getRootWidgetScreen[] = "?GetRootWidget@Screen@UI@@QEAAPEAVWidget@2@XZ";

inline constexpr char unbindWidgetProxy[] = "?Unbind@WidgetProxy@UI@@QEAAXXZ";
inline constexpr char bindChildWidget[] = "?Bind@WidgetProxy@UI@@QEAAXAEBV12@PEBD@Z";
inline constexpr char setTextureWidgetProxy[] = "?SetTexture@WidgetProxy@UI@@QEAA_NPEBD_K@Z";
inline constexpr char constructWidgetProxy[] = "??0WidgetProxy@UI@@QEAA@XZ";
inline constexpr char destroyWidgetProxy[] = "??1WidgetProxy@UI@@UEAA@XZ";

inline constexpr char activateScreenByPointer[] =
    "?ActivateScreen@ScreenManager@UI@@QEAAXPEAVScreen@2@W4ScreenActivationType@12@@Z";
inline constexpr char doInputScreenManager[] = "?DoInput@ScreenManager@UI@@QEAAXXZ";
inline constexpr char flushScreenManager[] = "?Flush@ScreenManager@UI@@QEAAXXZ";
inline constexpr char updateScreenManager[] = "?Update@ScreenManager@UI@@QEAAXM@Z";

} // namespace kivren::engine::dowde::exports
