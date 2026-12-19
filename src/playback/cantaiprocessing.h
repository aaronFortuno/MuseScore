// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QCoreApplication>
#include <algorithm>
#include <functional>
#include "async/asyncable.h"
#include "interactive/iinteractive.h"
#include "audio/common/audiotypes.h"

namespace mu::playback::cantai {
using OnlineTracks = std::map<muse::audio::TrackId, muse::audio::AudioResourceMeta>;

inline bool containsCantai(const OnlineTracks& tracks)
{
    return std::any_of(tracks.begin(), tracks.end(), [](const auto& track) {
        return track.second.attributeVal(u"musePack") == u"Cantai";
    });
}

// One outstanding decision per owner. Cancel, Escape, a dismissed dialog
// and a change of score or track list must all leave the engine untouched.
class ProcessingConfirmation : public muse::async::Asyncable
{
public:
    enum class Action { Once, Automatic };

    void invalidate() { ++m_revision; }

    void request(muse::IInteractive& ui, Action action, size_t count, std::function<void()> proceed)
    {
        if (m_pending) {
            return;
        }
        using UI = muse::IInteractive;
        const bool once = action == Action::Once;
        const auto title = once ? QCoreApplication::translate("cantai", "Process all online sounds?")
                                : QCoreApplication::translate("cantai", "Enable automatic processing?");
        const auto body = once
                          ? QCoreApplication::translate("cantai", "Online tracks in this score: %1. This includes Cantai and ignores the current selection. Processing may take time and use additional disk space. It will not turn on automatic processing.").arg(count)
                          : QCoreApplication::translate("cantai", "This setting applies throughout MuseScore. Cantai may start processing entire scores in the background, including passages outside your selection. To keep choosing passages yourself, cancel.");
        const auto label = once ? QCoreApplication::translate("cantai", "Process all tracks")
                                : QCoreApplication::translate("cantai", "Enable automatic processing");
        auto cancel = ui.buttonData(UI::Button::Cancel);
        cancel.accent = true;
        const UI::ButtonDatas buttons {
            cancel,
            UI::ButtonData(UI::Button::CustomButton, label.toStdString(), false, false, UI::AcceptRole)
        };
        const auto revision = m_revision;
        m_pending = true;
        auto promise = ui.warning(title.toStdString(), body.toStdString(), buttons, int(UI::Button::Cancel));
        promise.onResolve(this, [this, revision, proceed = std::move(proceed)](const UI::Result& result) {
            m_pending = false;
            if (revision == m_revision && result.isButton(UI::Button::CustomButton)) {
                proceed();
            }
        });
        promise.onReject(this, [this](int, const std::string&) { m_pending = false; });
    }

private:
    size_t m_revision = 0;
    bool m_pending = false;
};
}
