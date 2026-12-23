// Copyright 2026 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_ALERSE_BUBBLE_H_
#define CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_ALERSE_BUBBLE_H_

#include <memory>
#include <utility>

#include "base/functional/bind.h"
#include "base/location.h"
#include "base/task/sequenced_task_runner.h"
#include "ui/views/bubble/bubble_dialog_delegate_view.h"
#include "ui/views/widget/widget.h"

namespace alerse {

// Creates a bubble that deletes its widget and its delegate once it closes.
// Chromium's CreateBubbleDeprecated() leaves the delegate behind, which still
// hears its anchor widget's theme changes and crashes on them.
inline views::Widget* CreateSelfOwnedBubble(
    std::unique_ptr<views::BubbleDialogDelegate> delegate) {
  // The widget goes before its delegate: members are destroyed in reverse.
  struct Bubble {
    std::unique_ptr<views::BubbleDialogDelegate> delegate;
    std::unique_ptr<views::Widget> widget;
  };
  auto owned = std::make_unique<Bubble>();
  Bubble* bubble = owned.get();
  bubble->delegate = std::move(delegate);
  bubble->widget = views::BubbleDialogDelegate::CreateBubble(
      bubble->delegate.get(),
      base::BindOnce(
          [](std::unique_ptr<Bubble> bubble, views::Widget::ClosedReason) {
            // Its window is gone already, with the browser's: deleted now, as
            // the profile may follow.
            if (bubble->widget->IsClosed()) {
              return;
            }
            // Deleted later: this may run from inside the bubble's own events.
            bubble->widget->Hide();
            base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(
                FROM_HERE, std::move(bubble));
          },
          std::move(owned)));
  return bubble->widget.get();
}

}  // namespace alerse

#endif  // CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_ALERSE_BUBBLE_H_
