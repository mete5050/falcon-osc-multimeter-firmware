#include "openosc/ui/components/power_hold_overlay.hpp"
#include "zenit_mask.inc"

namespace {
constexpr lv_image_dsc_t zenitSide() { // constexpr: in flash, not DTCM
    using namespace openosc::ui;
    lv_image_dsc_t image{};
    image.header.magic = LV_IMAGE_HEADER_MAGIC;
    image.header.cf = LV_COLOR_FORMAT_A8;
    image.header.w = zenit_mask::SideWidth; image.header.h = zenit_mask::SideHeight;
    image.header.stride = zenit_mask::SideWidth;
    image.data_size = zenit_mask::SideWidth * zenit_mask::SideHeight;
    image.data = zenit_mask::Side;
    return image;
}
constexpr lv_image_dsc_t ZenitSide = zenitSide();
lv_obj_t *zenitImage(lv_obj_t *parent, uint32_t color) {
    auto *image = lv_image_create(parent);
    lv_image_set_src(image, &ZenitSide);
    lv_obj_set_pos(image, 0, 0);
    lv_obj_set_style_image_recolor(image, lv_color_hex(color), 0);
    lv_obj_set_style_image_recolor_opa(image, LV_OPA_COVER, 0);
    return image;
}
}

namespace openosc::ui {
void PowerHoldOverlay::create() {
    const Theme &theme = *theme_;
    root_ = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(root_);
    lv_obj_set_size(root_, 200, 60); // Falcon: 4 px taller for ZENIT.
    lv_obj_align(root_, LV_ALIGN_CENTER, 0, 0);
    Elements::overlayPanel(root_, theme);
    lv_obj_set_scrollable(root_, false);
    title_ = Elements::label(root_, "", 0, 8);
    lv_obj_set_width(title_, 200);
    lv_obj_set_style_text_align(title_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(title_, lv_color_hex(theme.foreground), 0);
    bar_ = lv_bar_create(root_);
    lv_obj_set_size(bar_, 176, 10);
    lv_obj_set_pos(bar_, 12, 34);
    lv_bar_set_range(bar_, 0, 100);
    lv_obj_set_style_bg_color(bar_, lv_color_hex(theme.grid), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(bar_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(bar_, lv_color_hex(theme.accent), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(bar_, LV_OPA_COVER, LV_PART_INDICATOR);
    // Falcon: ZENIT in the grid colour, and over it the same mask in the accent inside a box whose width
    // follows the hold (LVGL clips children to their parent): it fills from the tail to the nose.
    rocket_ = lv_obj_create(root_);
    lv_obj_remove_style_all(rocket_);
    lv_obj_set_size(rocket_, zenit_mask::SideWidth, zenit_mask::SideHeight);
    lv_obj_set_pos(rocket_, 12, 34);
    lv_obj_set_scrollable(rocket_, false);
    zenitImage(rocket_, theme.grid);
    fill_ = lv_obj_create(rocket_);
    lv_obj_remove_style_all(fill_);
    lv_obj_set_size(fill_, 0, zenit_mask::SideHeight);
    lv_obj_set_pos(fill_, 0, 0);
    lv_obj_set_scrollable(fill_, false);
    zenitImage(fill_, theme.accent);
    lv_obj_set_hidden(rocket_, true);
    lv_obj_set_hidden(root_, true);
}
void PowerHoldOverlay::show(int percent, const char *title, bool zenit) {
    if (!theme_) return;
    if (!root_) { if (percent < 0) return; create(); }
    if (percent >= 0) Elements::setText(title_, title);
    if (percent >= 0 && zenit != zenit_) {
        zenit_ = zenit; shown_ = -2; // Redraw in the other style.
        lv_obj_set_hidden(bar_, zenit); lv_obj_set_hidden(rocket_, !zenit);
    }
    if (percent == shown_) return;
    shown_ = percent;
    lv_obj_set_hidden(root_, percent < 0);
    if (percent < 0) return;
    if (zenit_) lv_obj_set_width(fill_, zenit_mask::SideWidth * (percent > 100 ? 100 : percent) / 100);
    else lv_bar_set_value(bar_, percent, LV_ANIM_OFF);
}
} // namespace openosc::ui
