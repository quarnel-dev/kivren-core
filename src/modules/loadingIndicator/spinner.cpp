// SPDX-License-Identifier: MPL-2.0

#include <cstdio>
#include <cstring>
#include "engine/dowde/previewBindings.hpp"
#include "modules/loadingIndicator/spinner.hpp"

namespace kivren::loadingIndicator {

using namespace kivren::preview;

namespace {

struct Proxy {
    alignas(16) unsigned char storage[4096]{};

    Proxy() {
        constructLabel(storage);
    }

    ~Proxy() {
        unbind(storage);
        destroyLabel(storage);
    }

    Proxy(const Proxy&) = delete;
    Proxy& operator=(const Proxy&) = delete;
};

} // namespace

bool ApplyFrame(void* screen, unsigned next) {
    auto* rootWidget = getRoot(screen);

    if (!rootWidget)
        return false;

    Proxy root, art;
    bindRaw(root.storage, rootWidget);

    if (getWidget(root.storage) != rootWidget)
        return false;

    bindChild(art.storage, root.storage, "artKivrenSpinner");
    auto* w = getWidget(art.storage);
    const auto* name = w ? widgetName(w) : nullptr;

    if (!name || std::strcmp(name, "artKivrenSpinner") != 0)
        return false;

    char texture[96]{};
    std::snprintf(texture, sizeof texture, "art/ui/textures/kivren_spinner_%02u.tga", next);

    return setTexture(art.storage, texture, 7961302);
}

// Resolve all three widgets before changing visibility. The label is localized
// by the UI; the ring textures contain no text.
bool SetLoading(void* screen, bool visible, bool showModel) {
    const char* names[]{"artKivrenSpinner", "txtKivrenLoadingModel", "custPreviewDisplay"};

    struct Generic {
        alignas(16) unsigned char storage[4096]{};
        Generic() {
            constructProxy(storage);
        }

        ~Generic() {
            unbind(storage);
            destroyProxy(storage);
        }
    } root, art, label, model;

    auto* rt = getRoot(screen);

    if (!rt)
        return false;

    bindRaw(root.storage, rt);

    if (getWidget(root.storage) != rt)
        return false;

    Generic* children[]{&art, &label, &model};

    for (unsigned i = 0; i < 3; i++) {
        bindChild(children[i]->storage, root.storage, names[i]);

        auto* w = getWidget(children[i]->storage);

        const auto* name = w ? widgetName(w) : nullptr;

        if (!name || std::strcmp(name, names[i]))
            return false;
    }

    setVisible(art.storage, visible);
    setVisible(label.storage, visible);
    setVisible(model.storage, showModel);

    return true;
}

} // namespace kivren::loadingIndicator
