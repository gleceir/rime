#!/usr/bin/env python3
# Converts glyphs of the Windows 11 "Segoe Fluent Icons" font, the icon font
# Aside's native chrome uses, to Chromium vector icons. It has two modes:
#
# - With --legacy-aside-icons it writes chrome/browser/ui/views/rime/
#   aside_icons.cc, Rime's own icons (ICONS below). Those now come from
#   lunicons_icons.py, so this is only kept to compare against.
# - With --icon-files it writes the .icon files of the window's caption
#   buttons (the Chrome* glyphs in ICON_FILES), which replace the Chromium
#   icons of the same paths when Rime's files are copied over the Chromium
#   tree. The rest of ICON_FILES lists the Chromium icons lunicons_icons.py
#   replaces with Lunicons, by the Fluent glyph each one used to be.
# - --settings-window is kept to compare against: rime_window_icons.ts now
#   comes from lunicons_icons.py too.
#
# Each icon is one glyph, converted to gfx::VectorIcon path commands: the
# glyph's em box is scaled to `size` DIPs, and its ink is centered in a canvas
# the size the icon is drawn at (20 DIPs in the toolbar and sidebar, 18 in the
# location bar), so it sits in the middle of its button. Glyphs drawn with
# straight lines move by whole DIPs only, so their lines stay sharp.
#
# Usage:
#   python fluent_icons.py [path/to/SegoeIcons.ttf] > aside_icons.cc
#   python fluent_icons.py --icon-files [--out DIR]... [path/to/SegoeIcons.ttf]
#   python fluent_icons.py --settings-window > rime_window_icons.ts
# --out defaults to rime/chromium; give it again (e.g. build/src) to also
# write the files into a Chromium tree.
# Needs fontTools (pip install fonttools).

import argparse
import os
import sys

from fontTools.pens.basePen import BasePen
from fontTools.pens.boundsPen import BoundsPen
from fontTools.pens.recordingPen import RecordingPen
from fontTools.pens.transformPen import TransformPen
from fontTools.ttLib import TTFont

# (icon name, codepoint, glyph size, canvas size, straight lines,
#  Segoe Fluent Icons name). Sizes in DIPs, matched to Aside at 100% display
# scale. Glyphs made of straight lines stay at 16, where their lines fall on
# whole pixels.
ICONS = [
    ("kBackIcon", 0xE76B, 16, 20, False, "ChevronLeft"),
    ("kForwardIcon", 0xE76C, 16, 20, False, "ChevronRight"),
    ("kReloadIcon", 0xE72C, 16, 20, True, "Refresh"),
    ("kStopIcon", 0xE711, 16, 20, True, "Cancel"),
    ("kSearchIcon", 0xE721, 14, 20, False, "Search"),
    ("kSidebarLeftIcon", 0xE90C, 16, 20, True, "DockLeft"),
    ("kSidebarRightIcon", 0xE90D, 16, 20, True, "DockRight"),
    ("kMenuIcon", 0xE712, 16, 20, False, "More"),
    ("kAddIcon", 0xE710, 14, 20, True, "Add"),
    ("kExtensionsIcon", 0xEA86, 16, 20, True, "Puzzle"),
    ("kStarIcon", 0xE734, 16, 18, False, "FavoriteStar"),
    ("kStarFilledIcon", 0xE735, 16, 18, False, "FavoriteStarFill"),
    ("kLinkIcon", 0xE71B, 16, 18, True, "Link"),
    # Segoe Fluent Icons has no bookmark ribbon: these are drawn in
    # CUSTOM_ICONS, and the codepoint is unused.
    ("kBookmarkIcon", 0xE734, 16, 18, True, "Bookmark"),
    ("kBookmarkFilledIcon", 0xE735, 16, 18, True, "BookmarkFill"),
]

# Flags for ICON_FILES.
STRAIGHT = 1  # Made of straight lines: moves by whole DIPs only.
FLIP = 2  # Mirrored in right-to-left UI (FLIPS_IN_RTL), as the original was.
ROTATE = 4  # Turned 90 degrees clockwise (the vertical "more" dots).
DOUBLE = 8  # Drawn twice side by side (a double chevron, which Segoe Fluent
            # Icons lacks).

# Chromium icons replaced by a Fluent glyph, for --icon-files:
# (.icon path in the Chromium tree, canvas size, codepoint, glyph size, flags,
#  Segoe Fluent Icons name). The canvas is the original icon's first (largest)
# CANVAS_DIMENSIONS; its other size reps are dropped, so the one rep scales.
# The glyph em is 0.8 of the canvas, the ratio of ICONS' 16 DIP glyphs on
# 20 DIP buttons; glyphs that look oversized at that size get less, as Search
# and Add do in ICONS.
ICON_FILES = [
    # Toolbar, app menu, tabs
    ("chrome/app/vector_icons/add.icon", 16, 0xE710, 11.2, STRAIGHT, "Add"),
    ("components/vector_icons/add_2.icon", 16, 0xE710, 11.2, STRAIGHT, "Add"),
    ("components/vector_icons/add_weight500_custom.icon",
     24, 0xE710, 16.8, STRAIGHT, "Add"),
    ("chrome/app/vector_icons/remove.icon",
     16, 0xE738, 11.2, STRAIGHT, "Remove"),
    ("chrome/app/vector_icons/close.icon", 24, 0xE711, 19.2, 0, "Cancel"),
    ("chrome/app/vector_icons/close_small.icon", 24, 0xE711, 14.4, 0, "Cancel"),
    ("chrome/app/vector_icons/close_weight500_custom.icon",
     24, 0xE711, 19.2, 0, "Cancel"),
    ("components/vector_icons/close.icon", 20, 0xE711, 16, 0, "Cancel"),
    ("components/vector_icons/close_small.icon", 20, 0xE711, 12, 0, "Cancel"),
    ("ui/views/vector_icons/close.icon", 24, 0xE711, 19.2, 0, "Cancel"),
    ("ui/message_center/vector_icons/close.icon",
     24, 0xE711, 19.2, 0, "Cancel"),
    ("components/vector_icons/arrow_back.icon", 24, 0xE72B, 19.2, 0, "Back"),
    ("components/vector_icons/arrow_forward.icon",
     24, 0xE72A, 19.2, 0, "Forward"),
    ("components/vector_icons/arrow_right_alt.icon",
     20, 0xE72A, 16, 0, "Forward"),
    ("components/vector_icons/arrow_right_flippable.icon",
     16, 0xE72A, 12.8, FLIP, "Forward"),
    ("components/vector_icons/arrow_downward.icon", 20, 0xE74B, 16, 0, "Down"),
    ("chrome/app/vector_icons/arrow_downward_alt.icon",
     24, 0xE74B, 19.2, 0, "Down"),
    ("chrome/app/vector_icons/arrow_upward.icon", 20, 0xE74A, 16, 0, "Up"),
    ("components/vector_icons/refresh.icon", 24, 0xE72C, 19.2, 0, "Refresh"),
    ("chrome/app/vector_icons/autorenew.icon", 16, 0xE895, 12.8, 0, "Sync"),
    ("components/omnibox/browser/vector_icons/autorenew.icon",
     16, 0xE895, 12.8, 0, "Sync"),
    ("components/vector_icons/sync.icon", 16, 0xE895, 12.8, 0, "Sync"),
    ("chrome/app/vector_icons/history.icon", 16, 0xE81C, 12.8, 0, "History"),
    ("components/vector_icons/history.icon", 20, 0xE81C, 16, 0, "History"),
    ("chrome/app/vector_icons/home.icon", 24, 0xE80F, 19.2, 0, "Home"),
    ("components/vector_icons/home.icon", 20, 0xE80F, 16, 0, "Home"),
    ("chrome/app/vector_icons/settings.icon", 16, 0xE713, 12.8, 0, "Settings"),
    ("components/vector_icons/settings.icon", 16, 0xE713, 12.8, 0, "Settings"),
    ("components/vector_icons/settings_filled.icon",
     16, 0xF8B0, 12.8, 0, "SettingsSolid"),
    ("ui/message_center/vector_icons/settings_filled.icon",
     24, 0xF8B0, 19.2, 0, "SettingsSolid"),
    ("chrome/app/vector_icons/print.icon", 16, 0xE749, 12.8, 0, "Print"),
    ("components/vector_icons/print.icon", 24, 0xE749, 19.2, 0, "Print"),
    ("chrome/app/vector_icons/zoom_in.icon", 20, 0xE8A3, 16, 0, "ZoomIn"),
    ("chrome/app/vector_icons/zoom_out.icon", 24, 0xE71F, 19.2, 0, "ZoomOut"),
    ("chrome/app/vector_icons/fullscreen.icon",
     16, 0xE740, 12.8, 0, "FullScreen"),
    ("chrome/app/vector_icons/open_in_full.icon",
     24, 0xE740, 19.2, 0, "FullScreen"),
    ("chrome/app/vector_icons/content_cut.icon", 16, 0xE8C6, 12.8, 0, "Cut"),
    ("chrome/app/vector_icons/content_paste.icon",
     16, 0xE77F, 12.8, 0, "Paste"),
    ("components/vector_icons/content_paste.icon",
     24, 0xE77F, 19.2, 0, "Paste"),
    ("components/vector_icons/content_copy.icon", 24, 0xE8C8, 19.2, 0, "Copy"),
    ("chrome/app/vector_icons/delete.icon", 20, 0xE74D, 16, 0, "Delete"),
    ("ui/views/vector_icons/delete.icon", 20, 0xE74D, 16, 0, "Delete"),
    # The app menu's More tools, and the toolbar's overflow button.
    ("chrome/app/vector_icons/home_repair_service.icon",
     20, 0xEC7A, 16, 0, "DeveloperTools"),
    ("chrome/app/vector_icons/keyboard_double_arrow_right.icon",
     20, 0xE76C, 16, STRAIGHT | DOUBLE | FLIP, "ChevronRight"),
    # The tab group editor's actions, drawn at 16 DIPs from 20 DIP originals.
    ("chrome/app/vector_icons/library_add.icon",
     20, 0xECCD, 16, STRAIGHT, "AddToGroup"),
    ("chrome/app/vector_icons/move_group.icon",
     20, 0xED6B, 16, STRAIGHT, "StackedExpand"),
    ("chrome/app/vector_icons/tab_close.icon",
     20, 0xED6A, 16, STRAIGHT, "StackedClose"),
    ("chrome/app/vector_icons/ungroup.icon",
     20, 0xEE47, 16, STRAIGHT, "PopOut"),
    ("chrome/app/vector_icons/edit.icon", 24, 0xE70F, 19.2, 0, "Edit"),
    ("components/vector_icons/edit.icon", 20, 0xE70F, 16, 0, "Edit"),
    ("components/vector_icons/edit_square.icon", 16, 0xE70F, 12.8, 0, "Edit"),
    ("chrome/app/vector_icons/download.icon", 24, 0xE896, 19.2, 0, "Download"),
    ("components/vector_icons/download.icon", 20, 0xE896, 16, 0, "Download"),
    ("chrome/app/vector_icons/incognito.icon",
     16, 0xE727, 12.8, 0, "InPrivate"),
    ("ui/views/vector_icons/incognito.icon", 20, 0xE727, 16, 0, "InPrivate"),
    ("components/omnibox/browser/vector_icons/incognito.icon",
     16, 0xE727, 12.8, 0, "InPrivate"),
    ("chrome/app/vector_icons/find_in_page.icon",
     16, 0xE721, 11.2, 0, "Search"),
    ("components/omnibox/browser/vector_icons/find_in_page.icon",
     20, 0xE721, 14, 0, "Search"),
    ("components/vector_icons/search.icon", 24, 0xE721, 16.8, 0, "Search"),
    ("chrome/app/vector_icons/hotel_class.icon",
     20, 0xE728, 16, 0, "FavoriteList"),
    ("chrome/app/vector_icons/bookmark_manager.icon",
     20, 0xE728, 16, 0, "FavoriteList"),
    ("chrome/app/vector_icons/star.icon", 16, 0xE734, 12.8, 0, "FavoriteStar"),
    ("components/omnibox/browser/vector_icons/star.icon",
     20, 0xE734, 16, 0, "FavoriteStar"),
    ("components/omnibox/browser/vector_icons/star_filled.icon",
     20, 0xE735, 16, 0, "FavoriteStarFill"),
    ("components/vector_icons/star_filled.icon",
     24, 0xE735, 19.2, 0, "FavoriteStarFill"),
    ("chrome/app/vector_icons/help_custom.icon",
     16, 0xE9CE, 12.8, 0, "Unknown"),
    ("components/vector_icons/help.icon", 20, 0xE9CE, 16, 0, "Unknown"),
    ("chrome/app/vector_icons/feedback.icon", 20, 0xED15, 16, 0, "Feedback"),
    ("components/vector_icons/feedback.icon", 24, 0xED15, 19.2, 0, "Feedback"),
    ("chrome/app/vector_icons/code.icon", 16, 0xE943, 12.8, 0, "Code"),
    ("components/vector_icons/code.icon", 24, 0xE943, 19.2, 0, "Code"),
    ("chrome/app/vector_icons/exit_to_app.icon",
     16, 0xF3B1, 12.8, 0, "SignOut"),
    ("chrome/app/vector_icons/logout.icon", 24, 0xF3B1, 19.2, 0, "SignOut"),
    ("chrome/app/vector_icons/grid_view.icon",
     20, 0xF0E2, 16, STRAIGHT, "GridView"),
    ("chrome/app/vector_icons/menu_book.icon",
     20, 0xE736, 16, 0, "ReadingMode"),
    ("chrome/app/vector_icons/qr_code.icon", 20, 0xED14, 16, 0, "QRCode"),
    ("chrome/app/vector_icons/qrcode_generator_custom.icon",
     18, 0xED14, 14.4, 0, "QRCode"),
    ("chrome/app/vector_icons/cast.icon",
     16, 0xF117, 12.8, 0, "ProjectToDevice"),
    ("components/vector_icons/cast.icon",
     16, 0xF117, 12.8, 0, "ProjectToDevice"),
    ("components/media_message_center/vector_icons/cast.icon",
     24, 0xF117, 19.2, 0, "ProjectToDevice"),
    ("chrome/app/vector_icons/screenshot_region.icon",
     24, 0xF407, 19.2, 0, "RectangularClipping"),
    ("chrome/app/vector_icons/web.icon", 24, 0xEB41, 19.2, 0, "Website"),
    ("chrome/app/vector_icons/web_asset.icon", 16, 0xEB41, 12.8, 0, "Website"),
    ("chrome/app/vector_icons/speed.icon", 20, 0xEC4A, 16, 0, "SpeedHigh"),
    ("chrome/app/vector_icons/timer.icon", 16, 0xE916, 12.8, 0, "Stopwatch"),
    ("chrome/app/vector_icons/schedule.icon", 24, 0xE823, 19.2, 0, "Recent"),
    ("ui/message_center/vector_icons/schedule.icon",
     24, 0xE823, 19.2, 0, "Recent"),
    ("chrome/app/vector_icons/bolt.icon", 16, 0xE945, 12.8, 0, "LightningBolt"),
    ("chrome/app/vector_icons/attach_file.icon", 16, 0xE723, 12.8, 0, "Attach"),
    ("chrome/app/vector_icons/add_circle.icon", 24, 0xECC8, 19.2, 0, "AddTo"),
    ("chrome/app/vector_icons/keep.icon", 20, 0xE718, 16, 0, "Pin"),
    ("ui/views/vector_icons/keep.icon", 24, 0xE718, 19.2, 0, "Pin"),
    ("ui/views/vector_icons/keep_filled.icon", 24, 0xE841, 19.2, 0, "PinFill"),
    ("chrome/app/vector_icons/keep_off.icon", 16, 0xE77A, 12.8, 0, "Unpin"),
    ("chrome/app/vector_icons/dock_to_left.icon",
     16, 0xE90C, 12.8, STRAIGHT, "DockLeft"),
    ("chrome/app/vector_icons/dock_to_right.icon",
     16, 0xE90D, 12.8, STRAIGHT, "DockRight"),
    ("chrome/app/vector_icons/more_vert.icon", 20, 0xE712, 16, ROTATE, "More"),
    ("ui/views/vector_icons/more_horiz.icon", 20, 0xE712, 16, 0, "More"),
    # Window caption glyphs are drawn at 10 DIPs on 16, as Windows draws them.
    ("chrome/app/vector_icons/chrome_minimize.icon",
     24, 0xE921, 15, STRAIGHT, "ChromeMinimize"),
    ("ui/views/window/vector_icons/chrome_minimize.icon",
     24, 0xE921, 15, STRAIGHT, "ChromeMinimize"),
    ("ui/views/window/vector_icons/chrome_maximize.icon",
     24, 0xE922, 15, STRAIGHT, "ChromeMaximize"),
    ("ui/views/window/vector_icons/chrome_restore.icon",
     16, 0xE923, 10, STRAIGHT, "ChromeRestore"),
    # Chevrons, checks, arrows
    ("chrome/app/vector_icons/chevron_right.icon",
     24, 0xE76C, 19.2, 0, "ChevronRight"),
    ("components/media_message_center/vector_icons/chevron_right.icon",
     24, 0xE76C, 19.2, 0, "ChevronRight"),
    ("chrome/app/vector_icons/keyboard_arrow_down.icon",
     24, 0xE70D, 19.2, 0, "ChevronDown"),
    ("chrome/app/vector_icons/keyboard_arrow_left.icon",
     16, 0xE76B, 12.8, 0, "ChevronLeft"),
    ("chrome/app/vector_icons/keyboard_arrow_right.icon",
     16, 0xE76C, 12.8, 0, "ChevronRight"),
    ("components/vector_icons/keyboard_arrow_down.icon",
     16, 0xE70D, 12.8, 0, "ChevronDown"),
    ("components/vector_icons/keyboard_arrow_up.icon",
     24, 0xE70E, 19.2, 0, "ChevronUp"),
    ("components/vector_icons/keyboard_arrow_right_flippable.icon",
     16, 0xE76C, 12.8, FLIP, "ChevronRight"),
    ("ui/message_center/vector_icons/keyboard_arrow_down.icon",
     16, 0xE70D, 12.8, 0, "ChevronDown"),
    ("ui/message_center/vector_icons/keyboard_arrow_up.icon",
     16, 0xE70E, 12.8, 0, "ChevronUp"),
    ("ui/views/vector_icons/arrow_drop_down.icon",
     20, 0xE70D, 12, 0, "ChevronDown"),
    ("ui/views/vector_icons/arrow_drop_up.icon",
     20, 0xE70E, 12, 0, "ChevronUp"),
    ("chrome/app/vector_icons/check.icon", 16, 0xE73E, 12.8, 0, "CheckMark"),
    ("chrome/app/vector_icons/check_small.icon",
     24, 0xE73E, 14.4, 0, "CheckMark"),
    ("ui/views/vector_icons/check.icon", 16, 0xE73E, 12.8, 0, "CheckMark"),
    ("ui/views/vector_icons/check_small.icon",
     24, 0xE73E, 14.4, 0, "CheckMark"),
    ("components/vector_icons/check_circle_filled.icon",
     24, 0xEC61, 19.2, 0, "CompletedSolid"),
    ("components/vector_icons/checklist.icon",
     24, 0xE9D5, 19.2, 0, "CheckList"),
    ("components/vector_icons/radio_button_checked.icon",
     20, 0xECCB, 16, 0, "RadioBtnOn"),
    ("ui/views/vector_icons/radio_button_checked.icon",
     24, 0xECCB, 19.2, 0, "RadioBtnOn"),
    ("components/vector_icons/cancel.icon", 20, 0xEA39, 16, 0, "ErrorBadge"),
    ("ui/views/vector_icons/cancel.icon", 20, 0xEA39, 16, 0, "ErrorBadge"),
    ("components/vector_icons/cancel_filled.icon",
     24, 0xEB90, 19.2, 0, "StatusErrorFull"),
    # Status
    ("chrome/app/vector_icons/info.icon", 24, 0xE946, 19.2, 0, "Info"),
    ("ui/views/vector_icons/info.icon", 20, 0xE946, 16, 0, "Info"),
    ("components/vector_icons/info.icon", 16, 0xE946, 12.8, 0, "Info"),
    ("components/omnibox/browser/vector_icons/info.icon",
     24, 0xE946, 19.2, 0, "Info"),
    ("components/vector_icons/info_filled.icon",
     24, 0xF167, 19.2, 0, "InfoSolid"),
    ("components/vector_icons/warning.icon", 20, 0xE7BA, 16, 0, "Warning"),
    ("components/vector_icons/warning_filled.icon",
     24, 0xF736, 19.2, 0, "WarningSolid"),
    ("chrome/app/vector_icons/warning_filled.icon",
     20, 0xF736, 16, 0, "WarningSolid"),
    ("components/vector_icons/error.icon", 24, 0xE783, 19.2, 0, "Error"),
    ("components/vector_icons/gpp_maybe.icon",
     24, 0xE730, 19.2, 0, "ReportHacked"),
    ("components/vector_icons/shield.icon", 20, 0xEA18, 16, 0, "Shield"),
    ("chrome/app/vector_icons/security.icon", 24, 0xEA18, 19.2, 0, "Shield"),
    # Location bar, page info, permissions
    ("components/omnibox/browser/vector_icons/page_info_custom.icon",
     24, 0xE9E9, 19.2, 0, "Equalizer"),
    ("components/vector_icons/tune.icon", 20, 0xE9E9, 16, 0, "Equalizer"),
    ("components/vector_icons/lock.icon", 24, 0xE72E, 19.2, 0, "Lock"),
    ("components/vector_icons/no_encryption.icon",
     16, 0xE785, 12.8, 0, "Unlock"),
    ("components/vector_icons/link.icon", 20, 0xE71B, 16, 0, "Link"),
    ("components/vector_icons/globe.icon", 16, 0xE774, 12.8, 0, "Globe"),
    ("chrome/app/vector_icons/globe.icon", 24, 0xE774, 19.2, 0, "Globe"),
    ("components/omnibox/browser/vector_icons/public.icon",
     16, 0xE774, 12.8, 0, "Globe"),
    ("components/vector_icons/videocam.icon", 20, 0xE714, 16, 0, "Video"),
    ("components/vector_icons/videocam_filled.icon",
     24, 0xEA0C, 19.2, 0, "VideoSolid"),
    ("components/vector_icons/mic.icon", 20, 0xE720, 16, 0, "Microphone"),
    ("components/vector_icons/mic_off.icon", 20, 0xEC54, 16, 0, "MicOff"),
    ("components/vector_icons/location_on.icon", 16, 0xECAF, 12.8, 0, "POI"),
    ("components/vector_icons/notifications.icon", 20, 0xEA8F, 16, 0, "Ringer"),
    ("components/vector_icons/notifications_filled.icon",
     24, 0xF2A5, 19.2, 0, "MobNotificationBellFilled"),
    ("components/vector_icons/notifications_off.icon",
     20, 0xE7ED, 16, 0, "RingerSilent"),
    ("components/vector_icons/sensors.icon", 24, 0xE957, 19.2, 0, "Sensor"),
    ("components/vector_icons/usb.icon", 24, 0xE88E, 19.2, 0, "USB"),
    ("components/vector_icons/bluetooth.icon",
     24, 0xE702, 19.2, 0, "Bluetooth"),
    ("components/vector_icons/bluetooth_connected.icon",
     24, 0xE702, 19.2, 0, "Bluetooth"),
    ("components/vector_icons/keyboard.icon",
     24, 0xE765, 19.2, 0, "KeyboardClassic"),
    ("components/vector_icons/volume_up.icon", 20, 0xE767, 16, 0, "Volume"),
    ("components/vector_icons/volume_off.icon", 20, 0xE74F, 16, 0, "Mute"),
    ("components/vector_icons/screen_share.icon",
     16, 0xF71C, 12.8, 0, "StartPresenting"),
    ("components/vector_icons/headphones.icon", 20, 0xE7F6, 16, 0, "Headphone"),
    ("components/vector_icons/fingerprint.icon",
     20, 0xE928, 16, 0, "Fingerprint"),
    ("chrome/app/vector_icons/fingerprint.icon",
     24, 0xE928, 19.2, 0, "Fingerprint"),
    ("components/vector_icons/passkey.icon",
     24, 0xEE7E, 19.2, 0, "FIDOPasskey"),
    ("components/vector_icons/password_manager.icon",
     20, 0xE8D7, 16, 0, "Permissions"),
    ("components/vector_icons/smart_card_reader.icon",
     20, 0xE963, 16, 0, "Smartcard"),
    ("components/vector_icons/router.icon", 20, 0xEB77, 16, 0, "GatewayRouter"),
    ("components/vector_icons/settings_ethernet.icon",
     24, 0xE839, 19.2, 0, "Ethernet"),
    ("components/vector_icons/visibility.icon", 24, 0xE890, 19.2, 0, "View"),
    ("components/vector_icons/visibility_off.icon",
     24, 0xED1A, 19.2, 0, "Hide"),
    ("ui/views/vector_icons/visibility.icon", 20, 0xE890, 16, 0, "View"),
    ("ui/views/vector_icons/visibility_off.icon", 20, 0xED1A, 16, 0, "Hide"),
    ("components/vector_icons/open_in_new_flippable.icon",
     20, 0xE8A7, 16, FLIP, "OpenInNewWindow"),
    ("ui/views/vector_icons/open_in_new.icon",
     20, 0xE8A7, 16, 0, "OpenInNewWindow"),
    ("chrome/app/vector_icons/open_in_new.icon",
     24, 0xE8A7, 19.2, 0, "OpenInNewWindow"),
    ("chrome/app/vector_icons/split_scene.icon",
     24, 0xF57C, 19.2, STRAIGHT, "SplitView"),
    ("components/vector_icons/folder_flippable.icon",
     20, 0xE8B7, 16, FLIP, "Folder"),
    ("components/vector_icons/folder_filled.icon",
     24, 0xE8D5, 19.2, 0, "FolderFill"),
    ("components/vector_icons/folder_open.icon",
     24, 0xE838, 19.2, 0, "FolderOpen"),
    # Profile, devices
    ("chrome/app/vector_icons/account_circle.icon",
     20, 0xE77B, 16, 0, "Contact"),
    ("components/vector_icons/account_circle.icon",
     24, 0xE77B, 19.2, 0, "Contact"),
    ("chrome/app/vector_icons/account_circle_filled.icon",
     24, 0xEA8C, 19.2, 0, "ContactSolid"),
    ("chrome/app/vector_icons/person_filled.icon",
     24, 0xEA8C, 19.2, 0, "ContactSolid"),
    ("chrome/app/vector_icons/account_box.icon",
     24, 0xE8D4, 19.2, 0, "Contact2"),
    ("ui/views/vector_icons/account_box.icon", 24, 0xE8D4, 19.2, 0, "Contact2"),
    ("chrome/app/vector_icons/person_add.icon",
     16, 0xE8FA, 12.8, 0, "AddFriend"),
    ("chrome/app/vector_icons/credit_card.icon",
     24, 0xE8C7, 19.2, 0, "PaymentCard"),
    ("components/vector_icons/devices.icon", 24, 0xE975, 19.2, 0, "Devices2"),
    ("chrome/app/vector_icons/devices.icon", 16, 0xE975, 12.8, 0, "Devices2"),
    ("components/vector_icons/desktop_windows.icon",
     20, 0xE7F4, 16, 0, "TVMonitor"),
    ("chrome/app/vector_icons/desktop_windows.icon",
     16, 0xE7F4, 12.8, 0, "TVMonitor"),
    ("chrome/app/vector_icons/tv.icon", 24, 0xE7F4, 19.2, 0, "TVMonitor"),
    ("chrome/app/vector_icons/laptop_windows.icon",
     24, 0xE7F8, 19.2, 0, "DeviceLaptopNoPic"),
    ("chrome/app/vector_icons/mobile.icon", 20, 0xE8EA, 16, 0, "CellPhone"),
    ("chrome/app/vector_icons/speaker.icon", 24, 0xE7F5, 19.2, 0, "Speakers"),
    # Media
    ("components/vector_icons/play_arrow.icon", 20, 0xE768, 16, 0, "Play"),
    ("components/vector_icons/play_arrow_filled_flippable.icon",
     24, 0xF5B0, 19.2, FLIP, "PlaySolid"),
    ("components/media_message_center/vector_icons/play_arrow_filled.icon",
     16, 0xF5B0, 12.8, 0, "PlaySolid"),
    ("components/vector_icons/pause.icon", 20, 0xE769, 16, STRAIGHT, "Pause"),
    ("components/vector_icons/pause_filled.icon",
     24, 0xE769, 19.2, STRAIGHT, "Pause"),
    ("components/media_message_center/vector_icons/pause_filled.icon",
     16, 0xE769, 12.8, STRAIGHT, "Pause"),
    ("chrome/app/vector_icons/pause_circle.icon",
     24, 0xF2D9, 19.2, 0, "CirclePause"),
    ("components/vector_icons/skip_next.icon", 24, 0xE893, 19.2, 0, "Next"),
    ("components/vector_icons/skip_next_filled.icon",
     24, 0xE893, 19.2, 0, "Next"),
    ("components/media_message_center/vector_icons/skip_next_filled.icon",
     16, 0xE893, 12.8, 0, "Next"),
    ("components/vector_icons/skip_previous.icon",
     24, 0xE892, 19.2, 0, "Previous"),
    ("components/vector_icons/skip_previous_filled.icon",
     24, 0xE892, 19.2, 0, "Previous"),
    ("components/media_message_center/vector_icons/skip_previous_filled.icon",
     16, 0xE892, 12.8, 0, "Previous"),
    ("components/vector_icons/replay.icon",
     24, 0xE777, 19.2, 0, "UpdateRestore"),
    ("components/vector_icons/replay_10.icon",
     24, 0xED3C, 19.2, 0, "SkipBack10"),
    ("components/vector_icons/subtitles.icon", 20, 0xED1E, 16, 0, "Subtitles"),
    # Omnibox, misc
    ("components/omnibox/browser/vector_icons/send.icon",
     20, 0xE724, 16, 0, "Send"),
    ("components/vector_icons/send.icon", 20, 0xE724, 16, 0, "Send"),
    ("ui/message_center/vector_icons/send_filled.icon",
     24, 0xE725, 19.2, 0, "SendFill"),
    ("components/omnibox/browser/vector_icons/share.icon",
     20, 0xE72D, 16, 0, "Share"),
    ("components/omnibox/browser/vector_icons/share_windows.icon",
     20, 0xE72D, 16, 0, "Share"),
    ("components/omnibox/browser/vector_icons/swap_vert.icon",
     16, 0xE8CB, 12.8, 0, "Sort"),
    ("components/omnibox/browser/vector_icons/equal.icon",
     24, 0xE94E, 19.2, 0, "CalculatorEqualTo"),
    ("components/omnibox/browser/vector_icons/book.icon",
     16, 0xE82D, 12.8, 0, "Dictionary"),
    ("components/omnibox/browser/vector_icons/wb_sunny.icon",
     16, 0xE706, 12.8, 0, "Brightness"),
    ("components/vector_icons/thumb_up.icon", 24, 0xE8E1, 19.2, 0, "Like"),
    ("components/vector_icons/thumb_up_filled.icon",
     24, 0xF3BF, 19.2, 0, "LikeSolid"),
    ("components/vector_icons/thumb_down.icon", 24, 0xE8E0, 19.2, 0, "Dislike"),
    ("components/vector_icons/thumb_down_filled.icon",
     24, 0xF3C0, 19.2, 0, "DislikeSolid"),
    ("components/vector_icons/undo.icon", 24, 0xE7A7, 19.2, 0, "Undo"),
    ("components/vector_icons/mail.icon", 24, 0xE715, 19.2, 0, "Mail"),
    ("components/vector_icons/chat.icon", 20, 0xE8BD, 16, 0, "Message"),
    ("components/vector_icons/sms.icon", 24, 0xE8BD, 19.2, 0, "Message"),
    ("components/vector_icons/call.icon", 20, 0xE717, 16, 0, "Phone"),
    ("components/vector_icons/call_end_filled.icon",
     24, 0xE778, 19.2, 0, "HangUp"),
    ("components/vector_icons/calendar_today.icon",
     24, 0xE787, 19.2, 0, "Calendar"),
    ("components/vector_icons/description.icon",
     24, 0xE8A5, 19.2, 0, "Document"),
    ("components/vector_icons/draft.icon", 24, 0xE7C3, 19.2, 0, "Page"),
    ("components/vector_icons/sticky_note_2.icon",
     20, 0xE70B, 16, 0, "QuickNote"),
    ("components/vector_icons/document_scanner.icon",
     16, 0xE8FE, 12.8, 0, "Scan"),
    ("components/vector_icons/photo.icon", 20, 0xE91B, 16, 0, "Photo"),
    ("chrome/app/vector_icons/image.icon", 16, 0xE91B, 12.8, 0, "Photo"),
    ("components/vector_icons/lightbulb.icon", 20, 0xEA80, 16, 0, "Lightbulb"),
    ("components/vector_icons/lightbulb_2.icon",
     24, 0xEA80, 19.2, 0, "Lightbulb"),
    ("components/vector_icons/wb_incandescent.icon",
     16, 0xEA80, 12.8, 0, "Lightbulb"),
    ("components/vector_icons/sell.icon", 20, 0xE8EC, 16, 0, "Tag"),
    ("components/vector_icons/shopping_bag.icon", 20, 0xE719, 16, 0, "Shop"),
    ("components/vector_icons/flight.icon", 20, 0xE709, 16, 0, "Airplane"),
    ("components/vector_icons/directions_car.icon", 24, 0xE804, 19.2, 0, "Car"),
    ("components/vector_icons/work.icon", 20, 0xE821, 16, 0, "Work"),
    ("components/vector_icons/science.icon", 24, 0xF196, 19.2, 0, "Beaker"),
    ("components/vector_icons/videogame_asset.icon", 20, 0xE7FC, 16, 0, "Game"),
    ("components/vector_icons/font_download.icon", 24, 0xE8D2, 19.2, 0, "Font"),
    ("components/vector_icons/chrome_extension.icon",
     20, 0xEA86, 16, STRAIGHT, "Puzzle"),
    # Rows of the app, tab and page menus, the bookmarks menu, page info and
    # the address bar that were still Material.
    ("chrome/app/vector_icons/new_window.icon",
     16, 0xE737, 12.8, STRAIGHT, "Favicon"),
    ("ui/views/vector_icons/new_window.icon",
     20, 0xE737, 16, STRAIGHT, "Favicon"),
    ("chrome/app/vector_icons/tab.icon", 24, 0xE710, 16.8, STRAIGHT, "Add"),
    ("chrome/app/vector_icons/file_save.icon", 24, 0xE74E, 19.2, 0, "Save"),
    ("chrome/app/vector_icons/filter_tilt_shift.icon",
     20, 0xF272, 16, 0, "Target"),
    ("chrome/app/vector_icons/list_alt.icon",
     20, 0xE7BC, 16, 0, "ReadingList"),
    ("components/vector_icons/picture_in_picture.icon",
     24, 0xEE49, 19.2, STRAIGHT, "MiniContract2"),
    ("chrome/app/vector_icons/toolbar.icon",
     16, 0xE728, 12.8, 0, "FavoriteList"),
    ("chrome/app/vector_icons/match_case.icon", 20, 0xE8D2, 16, 0, "Font"),
    ("chrome/app/vector_icons/backspace_filled.icon",
     16, 0xE750, 12.8, 0, "Backspace"),
    ("components/omnibox/browser/vector_icons/backspace_filled.icon",
     24, 0xE750, 19.2, 0, "Backspace"),
    ("components/vector_icons/database.icon", 24, 0xEE94, 19.2, 0, "Database"),
    ("chrome/app/vector_icons/split_scene_left.icon",
     24, 0xE90C, 19.2, STRAIGHT, "DockLeft"),
    ("chrome/app/vector_icons/split_scene_right.icon",
     24, 0xE90D, 19.2, STRAIGHT, "DockRight"),
    ("chrome/app/vector_icons/split_scene_down.icon",
     24, 0xE90E, 19.2, STRAIGHT, "DockBottom"),
]


# Icons drawn by hand, where no Fluent glyph fits or a glyph blurs: the
# app menu's three dots, Aside's refresh, a thin
# open circle with a solid arrowhead matched to its pixels at 100% display
# scale (20 DIP canvas), and the bookmark ribbon (18 DIP canvas).
CUSTOM_ICONS = {
    # Fluent's More is three dots of 1.25 DIPs radius centered between
    # pixels, which blur over three pixels at 100% scale. These are 3 DIP
    # dots centered on pixels, 5 DIPs apart (20 DIP canvas).
    "kMenuIcon": [
        "CIRCLE, 4.5f, 10.5f, 1.5f",
        "CIRCLE, 9.5f, 10.5f, 1.5f",
        "CIRCLE, 14.5f, 10.5f, 1.5f",
    ],
    # A ribbon with a notch at the bottom, in the Fluent glyphs' 1 DIP line,
    # on half pixels so the line stays sharp.
    "kBookmarkIcon": [
        "STROKE, 1.f",
        "MOVE_TO, 6.f, 2.5f",
        "LINE_TO, 12.f, 2.5f",
        "ARC_TO, 1.5f, 1.5f, 0, 0, 1, 13.5f, 4.f",
        "LINE_TO, 13.5f, 15.f",
        "LINE_TO, 9.f, 11.6f",
        "LINE_TO, 4.5f, 15.f",
        "LINE_TO, 4.5f, 4.f",
        "ARC_TO, 1.5f, 1.5f, 0, 0, 1, 6.f, 2.5f",
        "CLOSE",
    ],
    # The same ribbon, filled to its outline's outer edge.
    "kBookmarkFilledIcon": [
        "MOVE_TO, 6.f, 2.f",
        "LINE_TO, 12.f, 2.f",
        "ARC_TO, 2.f, 2.f, 0, 0, 1, 14.f, 4.f",
        "LINE_TO, 14.f, 16.f",
        "LINE_TO, 9.f, 12.2f",
        "LINE_TO, 4.f, 16.f",
        "LINE_TO, 4.f, 4.f",
        "ARC_TO, 2.f, 2.f, 0, 0, 1, 6.f, 2.f",
        "CLOSE",
    ],
    "kReloadIcon": [
        # The circle, open at the top right. Its round cap reaches past
        # where it starts.
        "STROKE, 1.4f",
        "MOVE_TO, 14.691f, 10.887f",
        "ARC_TO, 4.7f, 4.7f, 0, 1, 1, 9.346f, 5.946f",
        # The arrowhead at its top end, pointing right.
        "NEW_PATH",
        "MOVE_TO, 9.2f, 2.5f",
        "LINE_TO, 13.1f, 6.3f",
        "LINE_TO, 9.2f, 9.5f",
        "CLOSE",
    ],
}


def fmt(v):
  v = round(v, 3)
  if v == int(v):
    return str(int(v))
  return ("%.3f" % v).rstrip("0") + "f"


class IconPen(BasePen):

  def __init__(self, glyph_set, scale, offset, units_per_em):
    super().__init__(glyph_set)
    self.scale = scale
    self.offset = offset  # (x, y)
    self.upem = units_per_em
    self.commands = []

  def _pt(self, p):
    x, y = p
    return (fmt(x * self.scale + self.offset[0]),
            fmt((self.upem - y) * self.scale + self.offset[1]))

  def _moveTo(self, p):
    self.commands.append("MOVE_TO, %s, %s" % self._pt(p))

  def _lineTo(self, p):
    self.commands.append("LINE_TO, %s, %s" % self._pt(p))

  def _qCurveToOne(self, p1, p2):
    self.commands.append("QUADRATIC_TO, %s, %s, %s, %s" %
                         (self._pt(p1) + self._pt(p2)))

  def _curveToOne(self, p1, p2, p3):
    self.commands.append("CUBIC_TO, %s, %s, %s, %s, %s, %s" %
                         (self._pt(p1) + self._pt(p2) + self._pt(p3)))

  def _closePath(self):
    self.commands.append("CLOSE")


HEADER = """\
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

// Generated by rime/devutils/fluent_icons.py from Segoe Fluent Icons. Do not
// edit by hand.

#include "chrome/browser/ui/views/rime/aside_icons.h"

#include "components/vector_icons/cc_macros.h"
#include "ui/gfx/vector_icon_types.h"

#define DECLARE_VECTOR_COMMAND(x) using gfx::x;
DECLARE_VECTOR_COMMANDS

namespace rime {
"""


def draw_glyph(glyph_set, glyph_name, upem, size, canvas, straight,
               rotate=False, nudge_x=0):
  """Returns the glyph's path commands, scaled to `size` DIPs and centered in a
  `canvas` DIP square."""
  recording = RecordingPen()
  pen = recording
  if rotate:
    # Clockwise about the em's center; font y points up.
    pen = TransformPen(recording, (0, -1, 1, 0, 0, upem))
  glyph_set[glyph_name].draw(pen)
  scale = size / upem
  bounds = BoundsPen(glyph_set)
  recording.replay(bounds)
  x_min, y_min, x_max, y_max = bounds.bounds
  # Moves the ink's center, in canvas DIPs, to the canvas center.
  shift_x = canvas / 2 - (x_min + x_max) / 2 * scale
  shift_y = canvas / 2 - (2 * upem - y_min - y_max) / 2 * scale
  if straight:
    shift_x = round(shift_x - (canvas - size) / 2) + (canvas - size) / 2
    shift_y = round(shift_y - (canvas - size) / 2) + (canvas - size) / 2
  icon_pen = IconPen(glyph_set, scale, (shift_x + nudge_x, shift_y), upem)
  recording.replay(icon_pen)
  return icon_pen.commands


def write_cc(font):
  cmap = font.getBestCmap()
  glyph_set = font.getGlyphSet()
  upem = font["head"].unitsPerEm

  out = [HEADER.rstrip("\n")]
  for name, codepoint, size, canvas, straight, label in ICONS:
    base = name[1:-4]
    if name in CUSTOM_ICONS:
      commands = CUSTOM_ICONS[name]
      out.append("\n// %s, drawn by hand."
                 % label)
    else:
      commands = draw_glyph(glyph_set, cmap[codepoint], upem, size, canvas,
                            straight)
      out.append("\n// %s (U+%04X) at %d DIPs." % (label, codepoint, size))
    out.append("VECTOR_ICON_REP_TEMPLATE(k%sPath, CANVAS_DIMENSIONS, %d," %
               (base, canvas))
    out.append("FILL_RULE_NONZERO,")
    out.append(",\n".join(commands) + ")")
    out.append("VECTOR_ICON_TEMPLATE_CC(k%sRepList, %s, {k%sPath})" %
               (base, name, base))
  out.append("\n}  // namespace rime")
  sys.stdout.write("\n".join(out) + "\n")


# The sizes, in DIPs, each generated .icon has a rep for, largest first.
REP_CANVASES = (32, 24, 20, 18, 16)


def glyph_size(label, canvas):
  """The em size, in DIPs, to draw a glyph at in a `canvas` DIP rep. Fluent
  glyphs are drawn on a 16 DIP grid, so they are sharp at 16 and 32 only."""
  # The caption button glyphs are drawn at 10 DIPs, as Windows draws them.
  if label.startswith("Chrome"):
    return 10
  return 32 if canvas >= 32 else 16


def write_icon_files(font, out_dirs):
  cmap = font.getBestCmap()
  glyph_set = font.getGlyphSet()
  upem = font["head"].unitsPerEm

  written = 0
  for path, _, codepoint, _, flags, label in ICON_FILES:
    if not label.startswith("Chrome"):
      # Drawn from Lunicons by lunicons_icons.py, which reads this list.
      continue
    written += 1
    lines = [
        "// Generated by rime/devutils/fluent_icons.py from Segoe Fluent "
        "Icons: %s (U+%04X)." % (label, codepoint),
    ]
    # One rep per size Chromium draws icons at, largest first, so no size is
    # scaled from another. Each draws the glyph at its design size, on whole
    # pixels, so its 1 DIP lines stay sharp and all icons look the same size.
    for canvas in REP_CANVASES:
      size = glyph_size(label, canvas)
      if flags & DOUBLE:
        # Two chevrons a quarter of the em apart, on whole pixels.
        nudge = size // 8
        commands = (
            draw_glyph(glyph_set, cmap[codepoint], upem, size, canvas, True,
                       flags & ROTATE, -nudge) +
            draw_glyph(glyph_set, cmap[codepoint], upem, size, canvas, True,
                       flags & ROTATE, nudge))
      else:
        commands = draw_glyph(glyph_set, cmap[codepoint], upem, size, canvas,
                              True, flags & ROTATE)
      lines += ["", "CANVAS_DIMENSIONS, %d," % canvas]
      if flags & FLIP:
        lines.append("FLIPS_IN_RTL,")
      lines.append("FILL_RULE_NONZERO,")
      lines.append(",\n".join(commands))
    for out_dir in out_dirs:
      file_path = os.path.join(out_dir, path)
      os.makedirs(os.path.dirname(file_path), exist_ok=True)
      with open(file_path, "w", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
  sys.stderr.write("Wrote %d icons to %s\n" %
                   (written, ", ".join(out_dirs)))


# Icons for Rime's settings window, a page in the settings WebUI, written as
# SVG path data with --settings-window. (name, codepoint, straight lines,
# Segoe Fluent Icons name). Each is drawn at 16 DIPs in a 16 DIP box.
SETTINGS_WINDOW_ICONS = [
    ("general", 0xE713, False, "Settings"),
    ("appearance", 0xE790, False, "Color"),
    ("layout", 0xE90C, True, "DockLeft"),
    ("tabs", 0xE7C4, True, "TaskView"),
    ("links", 0xE71B, False, "Link"),
    ("search", 0xE721, False, "Search"),
    ("advanced", 0xE9E9, False, "Equalizer"),
    ("privacy", 0xEA18, False, "Shield"),
    ("services", 0xE774, False, "Globe"),
    ("passwords", 0xE8D7, False, "Permissions"),
    ("siteSettings", 0xEB41, True, "Website"),
    ("extensions", 0xEA86, True, "Puzzle"),
    ("languages", 0xF2B7, False, "LocaleLanguage"),
    ("accessibility", 0xE776, False, "EaseOfAccess"),
    ("shortcuts", 0xE765, True, "KeyboardClassic"),
    ("performance", 0xEC4A, False, "SpeedHigh"),
    ("allSettings", 0xE8A4, True, "BulletedList"),
    ("about", 0xE946, False, "Info"),
    ("openExternal", 0xE8A7, True, "OpenInNewWindow"),
]


class SvgPen(BasePen):

  def __init__(self, glyph_set, scale, offset, units_per_em):
    super().__init__(glyph_set)
    self.scale = scale
    self.offset = offset
    self.upem = units_per_em
    self.parts = []

  def _pt(self, p):
    x, y = p
    return "%s %s" % (fmt(x * self.scale + self.offset[0]).rstrip("f"),
                      fmt((self.upem - y) * self.scale +
                          self.offset[1]).rstrip("f"))

  def _moveTo(self, p):
    self.parts.append("M" + self._pt(p))

  def _lineTo(self, p):
    self.parts.append("L" + self._pt(p))

  def _qCurveToOne(self, p1, p2):
    self.parts.append("Q" + self._pt(p1) + " " + self._pt(p2))

  def _curveToOne(self, p1, p2, p3):
    self.parts.append("C" + " ".join(self._pt(p) for p in (p1, p2, p3)))

  def _closePath(self):
    self.parts.append("Z")


def write_settings_window_icons(font):
  cmap = font.getBestCmap()
  glyph_set = font.getGlyphSet()
  upem = font["head"].unitsPerEm
  size = canvas = 16
  out = [
      "// You can use, redistribute, and/or modify this source code under",
      "// the terms of the GPL-3.0 license that can be found in the LICENSE "
      "file.",
      "",
      "// Generated by rime/devutils/fluent_icons.py --settings-window from "
      "Segoe",
      "// Fluent Icons. Do not edit by hand. SVG path data in a 16 by 16 box.",
      "",
      "export const ICONS: Record<string, string> = {",
  ]
  for name, codepoint, straight, label in SETTINGS_WINDOW_ICONS:
    recording = RecordingPen()
    glyph_set[cmap[codepoint]].draw(recording)
    scale = size / upem
    bounds = BoundsPen(glyph_set)
    recording.replay(bounds)
    x_min, y_min, x_max, y_max = bounds.bounds
    shift_x = canvas / 2 - (x_min + x_max) / 2 * scale
    shift_y = canvas / 2 - (2 * upem - y_min - y_max) / 2 * scale
    # The font draws its glyphs on the 16 px grid, so centring them can only
    # move them off it: an odd-sized glyph, like Link's 9 px, would land on
    # half pixels and blur. Whole pixels only, which keeps a glyph that is a
    # half pixel off center where the font put it.
    shift_x = round(shift_x)
    shift_y = round(shift_y)
    pen = SvgPen(glyph_set, scale, (shift_x, shift_y), upem)
    recording.replay(pen)
    out.append("  // %s (U+%04X)." % (label, codepoint))
    out.append("  %s:\n      '%s'," % (name, "".join(pen.parts)))
  out.append("};")
  sys.stdout.write("\n".join(out) + "\n")


def main():
  parser = argparse.ArgumentParser()
  parser.add_argument("font", nargs="?",
                      default="C:/Windows/Fonts/SegoeIcons.ttf")
  parser.add_argument("--icon-files", action="store_true",
                      help="write ICON_FILES' .icon files")
  parser.add_argument("--settings-window", action="store_true",
                      help="write the settings window's SVG icons (TS)")
  parser.add_argument("--legacy-aside-icons", action="store_true",
                      help="write the old Fluent aside_icons.cc (replaced by "
                           "lunicons_icons.py)")
  parser.add_argument("--out", action="append",
                      help="tree to write .icon files into (repeatable)")
  args = parser.parse_args()
  font = TTFont(args.font)
  if args.settings_window:
    write_settings_window_icons(font)
  elif args.icon_files:
    out_dirs = args.out or [
        os.path.join(os.path.dirname(os.path.abspath(__file__)), "..",
                     "chromium")
    ]
    write_icon_files(font, [os.path.normpath(d) for d in out_dirs])
  elif args.legacy_aside_icons:
    write_cc(font)
  else:
    sys.exit("aside_icons.cc now comes from lunicons_icons.py. Use "
             "--icon-files or --settings-window, or --legacy-aside-icons "
             "to write the old Fluent version.")


if __name__ == "__main__":
  main()
