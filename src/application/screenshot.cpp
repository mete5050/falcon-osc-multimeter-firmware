#include "openosc/application/falcon_save.hpp"
#include "openosc/ui/editors/scope_actions.hpp"
#include "openosc/application/controller.hpp"
#include "openosc/i18n/text.hpp"
#include <cstdio>
#include <cstring>

namespace openosc {
void ApplicationController::startScreenshot(uint32_t now) {
    if (screenLease_.busy(now)) { view_.notify(Tooltip::Unavailable, tr(TextId::MsgScreenshotUsbScreenTransferInProgress),now); return; }
    if (data_.scopeArena().busy()&scope::AcquisitionArena::Trial) {
        view_.notify(Tooltip::Unavailable, tr(TextId::MsgScreenshotAcquisitionBusy),now);
        return;
    }
    screenLease_.revoke(); // An idle stream's buffer is taken: its late reads are refused.
    view_.dismissNotice(ApplicationView::Notice::ScreenshotSaved);
    lv_refr_now(nullptr);
    display_.settle(); // The frame just drawn is on screen: front() is it.
    auto *snapshot=screenshot::previewMemory();
    std::memcpy(snapshot,display_.frame(),BmpImage::PixelBytes);
    if (!shots_.start(snapshot,data_.scopeArena())) {
        if (imageShowing_) loadImage(now);
        view_.notify(Tooltip::Critical, shots_.error(),now); return;
    }
    if (imageShowing_) showImages();
    shotProgress_=0;
    screenshotProgress(now);
}
// "Saving screenshot: N%" for shotProgress_. Its own frame (as finishScreenshot's): the text is not
// on the stack of the caller's refresh and file work.
[[gnu::noinline]] void ApplicationController::screenshotProgress(uint32_t now) {
    char progress[64];
    i18n::format<TextId::ScreenshotSaving>(progress, sizeof progress, i18n::Integer(long(shotProgress_)));
    view_.notify(Tooltip::Progress, progress, now);
}
[[gnu::noinline]] void ApplicationController::finishScreenshot(uint32_t now) {
    if (imageShowing_) loadImage(now);
    if (!shots_.succeeded()) {
        falconRawAfterShot_ = false;
        view_.notify(Tooltip::Critical, shots_.error(), now);
        return;
    }
    const char *path = shots_.path();
    const char *separator = std::strrchr(path, '/');
    char message[96];
    i18n::format<TextId::ScreenshotSaved>(message, sizeof message, separator ? separator + 1 : path);
    view_.notify(Tooltip::Done, message, now, ApplicationView::Notice::ScreenshotSaved);
    if (falconRawAfterShot_) { falconRawAfterShot_ = false; falconRaw(now); } // Falcon §9 "both": the data next.
}

// Falcon §9: the HOLD/SAVE long press. Data (default): the scope's RAW.GZ capture + JSON, the DMM's trend
// CSV; the generator has no data to keep, so it takes the image. Both: the image first, then the data
// (the screenshot holds the acquisition arena the capture's gzip needs).
void ApplicationController::holdSave(uint32_t now) {
    const unsigned mode = falcon::holdSave < 3 ? falcon::holdSave : 0;
    if (mode == unsigned(falcon::HoldSave::Image)) { startScreenshot(now); return; }
    if (state_.mode == MeasurementMode::Oscilloscope) {
        if (mode == unsigned(falcon::HoldSave::Both)) { falconRawAfterShot_ = true; startScreenshot(now); return; }
        falconRaw(now);
        return;
    }
    if (state_.mode == MeasurementMode::Multimeter) {
        saveMeterTrend(now);
        if (mode == unsigned(falcon::HoldSave::Both)) startScreenshot(now);
        return;
    }
    startScreenshot(now);
}
void ApplicationController::falconRaw(uint32_t now) {
    if (analyzeAction(ui::ScopeActions::SaveRawGz, now)) falconSidecar_ = true;
}
[[gnu::noinline]] void ApplicationController::saveMeterTrend(uint32_t now) {
    const auto &meter = data_.meter();
    char path[48], message[96];
    if (!falcon::writeMeterTrend(meter.history(), data_.nowUs(), meter.latest().primary.quantity, path, sizeof path)) {
        view_.notify(Tooltip::Unavailable, "No trend to save", now);
        return;
    }
    const char *name = std::strrchr(path, '/');
    std::snprintf(message, sizeof message, "Saved %s", name ? name + 1 : path);
    view_.notify(Tooltip::Done, message, now);
}
}
