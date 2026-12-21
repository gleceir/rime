// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "third_party/blink/renderer/core/frame/rime_adaptive_dark_mode.h"

#include <algorithm>
#include <optional>

#include "third_party/blink/renderer/core/css/properties/longhands.h"
#include "third_party/blink/renderer/core/dom/document.h"
#include "third_party/blink/renderer/core/dom/element.h"
#include "third_party/blink/renderer/core/dom/node_traversal.h"
#include "third_party/blink/renderer/core/dom/text.h"
#include "third_party/blink/renderer/core/frame/local_frame.h"
#include "third_party/blink/renderer/core/frame/local_frame_view.h"
#include "third_party/blink/renderer/core/frame/settings.h"
#include "third_party/blink/renderer/core/html/html_element.h"
#include "third_party/blink/renderer/core/html_names.h"
#include "third_party/blink/renderer/core/layout/layout_text.h"
#include "third_party/blink/renderer/core/style/computed_style.h"
#include "third_party/blink/renderer/platform/graphics/color.h"
#include "ui/gfx/color_utils.h"

namespace blink {

namespace {

// Stage 0.
constexpr float kDarkBackgroundLuminance = 0.375f;
constexpr float kLightBackgroundLuminance = 0.5f;
constexpr float kLightTextLuminance = 0.6f;
constexpr float kDarkTextLuminance = 0.4f;
constexpr float kRootWeight = 4.0f;
constexpr float kTextWeight = 2.0f;
constexpr float kBoxWeight = 1.0f;
constexpr int kMinTextCharacters = 100;
constexpr int kMinBoxes = 3;
constexpr float kMinBoxOpacity = 0.3f;
constexpr int kMaxNodesVisited = 5000;

// Verdict thresholds, both stages.
constexpr float kDarkScore = 0.6f;
constexpr float kLightScore = 0.4f;

// Stage 1.
constexpr int kGridColumns = 16;
constexpr int kGridRows = 12;
constexpr float kMinOpaqueAlpha = 0.5f;
constexpr float kMaxMediaShare = 0.9f;

float Luminance(const Color& color) {
  SkColor4f c = color.toSkColor4f();
  const float a = std::clamp(c.fA, 0.0f, 1.0f);
  // Composite on white, the canvas color of a page that sets none.
  SkColor4f on_white = {c.fR * a + (1.0f - a), c.fG * a + (1.0f - a),
                        c.fB * a + (1.0f - a), 1.0f};
  return color_utils::GetRelativeLuminance4f(on_white);
}

Color BackgroundOf(const ComputedStyle& style) {
  return style.VisitedDependentColor(GetCSSPropertyBackgroundColor());
}

// The root background: the root element's, else the body's, else white.
Color RootBackground(Document& document) {
  for (Element* element :
       {static_cast<Element*>(document.documentElement()),
        static_cast<Element*>(document.body())}) {
    if (!element) {
      continue;
    }
    if (const ComputedStyle* style = element->GetComputedStyle()) {
      Color bg = BackgroundOf(*style);
      if (bg.Alpha() > 0.0f) {
        return bg;
      }
    }
  }
  return Color::kWhite;
}

bool IsMediaElement(const Element& element) {
  return element.HasTagName(html_names::kCanvasTag) ||
         element.HasTagName(html_names::kVideoTag) ||
         element.HasTagName(html_names::kIFrameTag) ||
         element.HasTagName(html_names::kEmbedTag) ||
         element.HasTagName(html_names::kObjectTag);
}

RimeAdaptiveDarkMode::Verdict FromScore(float score) {
  if (score > kDarkScore) {
    return RimeAdaptiveDarkMode::Verdict::kDark;
  }
  if (score < kLightScore) {
    return RimeAdaptiveDarkMode::Verdict::kLight;
  }
  return RimeAdaptiveDarkMode::Verdict::kUnknown;
}

}  // namespace

// static
const char RimeAdaptiveDarkMode::kSupplementName[] = "RimeAdaptiveDarkMode";

RimeAdaptiveDarkMode::RimeAdaptiveDarkMode(Document& document)
    : Supplement<Document>(document) {}

void RimeAdaptiveDarkMode::Trace(Visitor* visitor) const {
  Supplement<Document>::Trace(visitor);
}

// static
bool RimeAdaptiveDarkMode::IsPageAlreadyDark(const Document& document) {
  LocalFrame* frame = document.GetFrame();
  if (!frame) {
    return false;
  }
  const Document* top_document = &document;
  if (!frame->IsMainFrame()) {
    auto* top = DynamicTo<LocalFrame>(&frame->Tree().Top());
    // Out-of-process iframes can't see the top-level verdict; they adapt.
    if (!top || !top->GetDocument()) {
      return false;
    }
    top_document = top->GetDocument();
  }
  auto* self =
      Supplement<Document>::From<RimeAdaptiveDarkMode>(*top_document);
  return self && self->verdict_ == Verdict::kDark;
}

// static
bool RimeAdaptiveDarkMode::ShouldEvaluate(Document& document) {
  LocalFrame* frame = document.GetFrame();
  if (!frame || !frame->IsMainFrame() || !frame->IsOutermostMainFrame() ||
      document.IsInitialEmptyDocument() || document.Printing() ||
      !document.IsHTMLDocument()) {
    return false;
  }
  const Settings* settings = document.GetSettings();
  if (!settings || !settings->GetForceDarkModeEnabled()) {
    return false;
  }
  auto* self = Supplement<Document>::From<RimeAdaptiveDarkMode>(document);
  return !self || !self->locked_;
}

// static
void RimeAdaptiveDarkMode::DidFinishParsing(Document& document) {
  if (!ShouldEvaluate(document) ||
      !document.HaveRenderBlockingStylesheetsLoaded()) {
    return;
  }
  document.UpdateStyleAndLayoutTree();
  Verdict verdict = EvaluateStyleVote(document);
  auto* self = Supplement<Document>::From<RimeAdaptiveDarkMode>(document);
  if (!self) {
    self = MakeGarbageCollected<RimeAdaptiveDarkMode>(document);
    Supplement<Document>::ProvideTo(document, self);
  }
  self->SetVerdict(document, verdict);
}

// static
void RimeAdaptiveDarkMode::DidFinishLoad(Document& document) {
  if (!ShouldEvaluate(document) || !document.GetLayoutView()) {
    return;
  }
  auto* self = Supplement<Document>::From<RimeAdaptiveDarkMode>(document);
  if (!self) {
    self = MakeGarbageCollected<RimeAdaptiveDarkMode>(document);
    Supplement<Document>::ProvideTo(document, self);
  }
  document.UpdateStyleAndLayout(DocumentUpdateReason::kUnknown);
  Verdict verdict = EvaluateViewportArea(document);
  // Stage 1 can't tell (for example, mostly media): keep the stage 0 verdict.
  if (verdict == Verdict::kUnknown) {
    verdict = self->verdict_;
  }
  self->SetVerdict(document, verdict);
  self->locked_ = true;
}

// Stage 0: a weighted vote over style alone.
// static
RimeAdaptiveDarkMode::Verdict RimeAdaptiveDarkMode::EvaluateStyleVote(
    Document& document) {
  float score = 0.0f;
  float weight = 0.0f;

  const float root_luminance = Luminance(RootBackground(document));
  score += kRootWeight * (root_luminance < kDarkBackgroundLuminance ? 1 : 0);
  weight += kRootWeight;

  int light_chars = 0;
  int dark_chars = 0;
  int dark_boxes = 0;
  int light_boxes = 0;
  int visited = 0;
  Element* root = document.documentElement();
  Element* body = document.body();
  for (Node& node : NodeTraversal::DescendantsOf(document)) {
    if (++visited > kMaxNodesVisited) {
      break;
    }
    if (auto* text = DynamicTo<Text>(node)) {
      const LayoutText* layout_text = text->GetLayoutObject();
      if (!layout_text) {
        continue;
      }
      const ComputedStyle* style = &layout_text->Style();
      const int chars = text->data().StripWhiteSpace().length();
      if (!chars) {
        continue;
      }
      Color color = style->VisitedDependentColor(GetCSSPropertyColor());
      // Under forced darkening the initial text color resolves to white in
      // the dark scheme; white text there says nothing about the page.
      if (style->ColorSchemeForced() && color == Color::kWhite) {
        continue;
      }
      const float luminance = Luminance(color);
      if (luminance > kLightTextLuminance) {
        light_chars += chars;
      } else if (luminance < kDarkTextLuminance) {
        dark_chars += chars;
      }
      continue;
    }
    auto* element = DynamicTo<Element>(node);
    if (!element || element == root || element == body ||
        !element->GetLayoutObject()) {
      continue;
    }
    const ComputedStyle* style = element->GetComputedStyle();
    if (!style || style->HasBackgroundImage()) {
      continue;
    }
    Color bg = BackgroundOf(*style);
    if (bg.Alpha() * style->Opacity() < kMinBoxOpacity) {
      continue;
    }
    const float luminance = Luminance(bg);
    if (luminance < kDarkBackgroundLuminance) {
      ++dark_boxes;
    } else if (luminance > kLightBackgroundLuminance) {
      ++light_boxes;
    }
  }

  if (light_chars + dark_chars >= kMinTextCharacters) {
    score += kTextWeight * light_chars / (light_chars + dark_chars);
    weight += kTextWeight;
  }
  if (dark_boxes + light_boxes >= kMinBoxes) {
    score += kBoxWeight * dark_boxes / (dark_boxes + light_boxes);
    weight += kBoxWeight;
  }
  return FromScore(score / weight);
}

// Stage 1: the dark share of the viewport, from a grid of hit tests. Each
// sample takes the background of the topmost element under it that paints a
// mostly opaque background; with none, the root background.
// static
RimeAdaptiveDarkMode::Verdict RimeAdaptiveDarkMode::EvaluateViewportArea(
    Document& document) {
  LocalFrameView* view = document.View();
  if (!view) {
    return Verdict::kUnknown;
  }
  const gfx::Size size = view->GetLayoutSize();
  if (size.IsEmpty()) {
    return Verdict::kUnknown;
  }
  const float root_luminance = Luminance(RootBackground(document));
  int dark = 0;
  int light = 0;
  int media = 0;
  for (int row = 0; row < kGridRows; ++row) {
    for (int col = 0; col < kGridColumns; ++col) {
      const double x = (col + 0.5) * size.width() / kGridColumns;
      const double y = (row + 0.5) * size.height() / kGridRows;
      std::optional<float> luminance;
      bool is_media = false;
      for (Element* element = document.ElementFromPoint(x, y); element;
           element = element->ParentOrShadowHostElement()) {
        if (element == document.documentElement() ||
            element == document.body()) {
          break;
        }
        if (IsMediaElement(*element)) {
          is_media = true;
          break;
        }
        const ComputedStyle* style = element->GetComputedStyle();
        if (!style || style->HasBackgroundImage()) {
          continue;
        }
        Color bg = BackgroundOf(*style);
        if (bg.Alpha() * style->Opacity() >= kMinOpaqueAlpha) {
          luminance = Luminance(bg);
          break;
        }
      }
      if (is_media) {
        ++media;
        continue;
      }
      if (luminance.value_or(root_luminance) < kDarkBackgroundLuminance) {
        ++dark;
      } else {
        ++light;
      }
    }
  }
  const int total = dark + light + media;
  if (!total || static_cast<float>(media) / total > kMaxMediaShare ||
      dark + light == 0) {
    return Verdict::kUnknown;
  }
  return FromScore(static_cast<float>(dark) / (dark + light));
}

void RimeAdaptiveDarkMode::SetVerdict(Document& document, Verdict verdict) {
  const bool was_dark = verdict_ == Verdict::kDark;
  verdict_ = verdict;
  if (was_dark == (verdict_ == Verdict::kDark)) {
    return;
  }
  // Re-resolve forced darkening for this page's same-process frames.
  LocalFrame* frame = document.GetFrame();
  if (!frame) {
    return;
  }
  for (Frame* f = frame; f; f = f->Tree().TraverseNext(frame)) {
    auto* local = DynamicTo<LocalFrame>(f);
    if (local && local->GetDocument()) {
      local->GetDocument()->ColorSchemeChanged();
    }
  }
}

}  // namespace blink
