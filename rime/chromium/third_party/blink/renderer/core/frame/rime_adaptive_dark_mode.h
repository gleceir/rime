// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef THIRD_PARTY_BLINK_RENDERER_CORE_FRAME_RIME_ADAPTIVE_DARK_MODE_H_
#define THIRD_PARTY_BLINK_RENDERER_CORE_FRAME_RIME_ADAPTIVE_DARK_MODE_H_

#include "third_party/blink/renderer/core/core_export.h"
#include "third_party/blink/renderer/platform/heap/garbage_collected.h"
#include "third_party/blink/renderer/platform/supplementable.h"

namespace blink {

class Document;

// Rime: adaptive dark mode's "is this page already dark?" check.
//
// When forced darkening is on, the top-level document is checked twice:
//  - stage 0, when parsing finishes: a weighted vote over the root
//    background, the text colors and the element backgrounds;
//  - stage 1, after the load event: the share of the viewport that is dark,
//    sampled on a grid of hit tests.
// A page found to be dark is not darkened. The verdict locks after stage 1.
// Same-process iframes follow their top-level document's verdict.
class CORE_EXPORT RimeAdaptiveDarkMode final
    : public GarbageCollected<RimeAdaptiveDarkMode>,
      public Supplement<Document> {
 public:
  static const char kSupplementName[];

  enum class Verdict { kUnknown, kLight, kDark };

  explicit RimeAdaptiveDarkMode(Document&);

  // True if |document| belongs to a page whose top-level document was found
  // to be dark already.
  static bool IsPageAlreadyDark(const Document& document);

  // Stage hooks, called from Document.
  static void DidFinishParsing(Document& document);
  static void DidFinishLoad(Document& document);

  void Trace(Visitor* visitor) const override;

 private:
  static bool ShouldEvaluate(Document& document);
  static Verdict EvaluateStyleVote(Document& document);
  static Verdict EvaluateViewportArea(Document& document);
  void SetVerdict(Document& document, Verdict verdict);

  Verdict verdict_ = Verdict::kUnknown;
  bool locked_ = false;
};

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_CORE_FRAME_RIME_ADAPTIVE_DARK_MODE_H_
