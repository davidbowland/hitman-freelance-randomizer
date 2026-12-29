#include "ConcealItems.h"

#include "RepoText.h"

#include <Glacier/CompileReflection.h>
#include <Glacier/ZObject.h>
#include <Glacier/ZPrimitives.h>
#include <Glacier/ZString.h>

#include <string_view>

namespace {

using EntryArray = TArray<SDynamicObjectKeyValuePair>;

int8_t BoolFlag(const ZObjectRef& p_Value) {
    const bool* s_Bool = p_Value.As<bool>();
    return s_Bool ? (*s_Bool ? 1 : 0) : -1;
}

// Fills p_Out from one entry; false when it has no InventoryCategoryIcon. Runs inside the scan's guard.
bool FillConcealEntry(ZDynamicObject& p_Entry, RepoConcealEntry* p_Out) {
    EntryArray* s_Pairs = p_Entry.As<EntryArray>();

    if (!s_Pairs)
        return false;

    bool s_Item = false;
    p_Out->canConceal = -1;
    p_Out->frisked = -1;

    for (size_t i = 0; i < s_Pairs->size(); ++i) {
        SDynamicObjectKeyValuePair& s_Pair = (*s_Pairs)[i];
        const std::string_view s_Key = s_Pair.sKey.ToStringView();

        if (s_Key == "InventoryCategoryIcon") {
            CopyStringOnly(s_Pair.value, p_Out->icon, sizeof(p_Out->icon));
            s_Item = true;
        }
        else if (s_Key == "Title") {
            CopyStringOnly(s_Pair.value, p_Out->title, sizeof(p_Out->title));
        }
        else if (s_Key == "CommonName") {
            CopyStringOnly(s_Pair.value, p_Out->commonName, sizeof(p_Out->commonName));
        }
        else if (s_Key == "ItemSize") {
            if (ZString* s_Text = s_Pair.value.As<ZString>()) {
                p_Out->itemSizeValue = s_Text;
                const std::string_view s_View = s_Text->ToStringView();
                CopyText(s_View.data(), s_View.size(), p_Out->itemSize, sizeof(p_Out->itemSize));
            }
        }
        else if (s_Key == "HolsterAbility") {
            if (ZString* s_Text = s_Pair.value.As<ZString>()) {
                p_Out->holsterValue = s_Text;
                const std::string_view s_View = s_Text->ToStringView();
                CopyText(s_View.data(), s_View.size(), p_Out->holster, sizeof(p_Out->holster));
            }
        }
        else if (s_Key == "HitmanCanConceal") {
            p_Out->canConceal = BoolFlag(s_Pair.value);
        }
        else if (s_Key == "IsCheckedWhenFrisked") {
            p_Out->frisked = BoolFlag(s_Pair.value);
        }
    }

    return s_Item;
}

} // namespace

uint32_t ScanConcealItems(ProRepository& p_Repo, std::vector<RepoConcealEntry>& p_Out, size_t* p_Overflow,
                          size_t* p_Scanned) {
    return p_Repo.ScanEntries("a conceal item scan", &FillConcealEntry, p_Out, p_Overflow, p_Scanned);
}
