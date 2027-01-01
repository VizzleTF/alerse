// Copyright 2027 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_ALERSE_TABS_ALERSE_SHARED_TABS_FACTORY_H_
#define CHROME_BROWSER_ALERSE_TABS_ALERSE_SHARED_TABS_FACTORY_H_

#include <memory>

#include "base/no_destructor.h"
#include "chrome/browser/profiles/profile_keyed_service_factory.h"

class Profile;

namespace alerse {

class SharedTabs;

class SharedTabsFactory : public ProfileKeyedServiceFactory {
 public:
  // Null for a profile that never syncs, such as an Incognito one.
  static SharedTabs* GetForProfile(Profile* profile);
  static SharedTabsFactory* GetInstance();

 private:
  friend base::NoDestructor<SharedTabsFactory>;

  SharedTabsFactory();
  ~SharedTabsFactory() override;

  // BrowserContextKeyedServiceFactory:
  std::unique_ptr<KeyedService> BuildServiceInstanceForBrowserContext(
      content::BrowserContext* context) const override;
};

}  // namespace alerse

#endif  // CHROME_BROWSER_ALERSE_TABS_ALERSE_SHARED_TABS_FACTORY_H_
