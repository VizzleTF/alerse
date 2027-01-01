// Copyright 2027 The Alerse Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/alerse_tabs/alerse_shared_tabs_factory.h"

#include "base/functional/bind.h"
#include "chrome/browser/alerse_tabs/alerse_shared_tabs.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/sync/data_type_store_service_factory.h"
#include "chrome/common/channel_info.h"
#include "components/sync/base/data_type.h"
#include "components/sync/base/report_unrecoverable_error.h"
#include "components/sync/model/client_tag_based_data_type_processor.h"
#include "components/sync/model/data_type_store_service.h"

namespace alerse {

// static
SharedTabs* SharedTabsFactory::GetForProfile(Profile* profile) {
  return static_cast<SharedTabs*>(
      GetInstance()->GetServiceForBrowserContext(profile, /*create=*/true));
}

// static
SharedTabsFactory* SharedTabsFactory::GetInstance() {
  static base::NoDestructor<SharedTabsFactory> instance;
  return instance.get();
}

SharedTabsFactory::SharedTabsFactory()
    : ProfileKeyedServiceFactory(
          "AlerseSharedTabs",
          ProfileSelections::Builder()
              .WithRegular(ProfileSelection::kOriginalOnly)
              .WithAshInternals(ProfileSelection::kNone)
              .Build()) {
  DependsOn(DataTypeStoreServiceFactory::GetInstance());
}

SharedTabsFactory::~SharedTabsFactory() = default;

std::unique_ptr<KeyedService>
SharedTabsFactory::BuildServiceInstanceForBrowserContext(
    content::BrowserContext* context) const {
  return std::make_unique<SharedTabs>(
      std::make_unique<syncer::ClientTagBasedDataTypeProcessor>(
          syncer::WORKSPACE_DESK,
          base::BindRepeating(&syncer::ReportUnrecoverableError,
                              chrome::GetChannel())),
      DataTypeStoreServiceFactory::GetForProfile(
          Profile::FromBrowserContext(context))
          ->GetStoreFactory());
}

}  // namespace alerse
