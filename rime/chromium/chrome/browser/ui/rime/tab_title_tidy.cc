// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/rime/tab_title_tidy.h"

#include <string_view>

#include "base/strings/string_util.h"
#include "url/gurl.h"

namespace rime {

namespace {

// Sites that end their titles with their own name, after one of kSeparators.
// Hosts match themselves and their subdomains.
struct SiteName {
  std::string_view host;
  std::u16string_view name;
};

constexpr SiteName kSiteNames[] = {
    {"youtube.com", u"YouTube"},
    {"linkedin.com", u"LinkedIn"},
    {"x.com", u"X"},
    {"twitter.com", u"X"},
    {"twitter.com", u"Twitter"},
    {"wikipedia.org", u"Wikipedia"},
    {"docs.google.com", u"Google Docs"},
    {"docs.google.com", u"Google Sheets"},
    {"docs.google.com", u"Google Slides"},
    {"docs.google.com", u"Google Forms"},
    {"drive.google.com", u"Google Drive"},
    {"mail.google.com", u"Gmail"},
    {"github.com", u"GitHub"},
    {"stackoverflow.com", u"Stack Overflow"},
    {"superuser.com", u"Super User"},
    {"medium.com", u"Medium"},
    {"reddit.com", u"Reddit"},
    {"facebook.com", u"Facebook"},
    {"netflix.com", u"Netflix"},
    {"twitch.tv", u"Twitch"},
    {"spotify.com", u"Spotify"},
    {"figma.com", u"Figma"},
    {"learn.microsoft.com", u"Microsoft Learn"},
    {"developer.mozilla.org", u"MDN"},
};

// Sites that start some titles with their own name, as GitHub's repository
// pages do ("GitHub - owner/repo: description").
struct SitePrefix {
  std::string_view host;
  std::u16string_view prefix;
};

constexpr SitePrefix kSitePrefixes[] = {
    {"github.com", u"GitHub - "},
};

constexpr std::u16string_view kSeparators[] = {
    u" - ", u" \u2013 ", u" \u2014 ", u" | ", u" \u00B7 ", u" / ", u" : ",
};

bool HostMatches(std::string_view host, std::string_view domain) {
  if (host == domain) {
    return true;
  }
  return host.size() > domain.size() &&
         host.ends_with(domain) &&
         host[host.size() - domain.size() - 1] == '.';
}

bool IsDigit(char16_t c) {
  return c >= u'0' && c <= u'9';
}

// Removes an unread counter from the front: "(3) ", "(999+) " or "[12] ".
// Counters have at most three digits, so a year such as "(2024) " stays.
std::u16string_view StripCounter(std::u16string_view title) {
  constexpr size_t kMaxCounterDigits = 3;
  if (title.size() < 4 || (title[0] != u'(' && title[0] != u'[')) {
    return title;
  }
  const char16_t close = title[0] == u'(' ? u')' : u']';
  size_t i = 1;
  while (i < title.size() && IsDigit(title[i])) {
    ++i;
  }
  if (i == 1 || i - 1 > kMaxCounterDigits) {
    return title;
  }
  if (i < title.size() && title[i] == u'+') {
    ++i;
  }
  if (i >= title.size() || title[i] != close) {
    return title;
  }
  ++i;
  while (i < title.size() && title[i] == u' ') {
    ++i;
  }
  return title.substr(i);
}

// Removes `<separator><name>` from the end.
std::u16string_view StripSiteName(std::u16string_view title,
                                  std::u16string_view name) {
  if (!title.ends_with(name)) {
    return title;
  }
  const std::u16string_view rest = title.substr(0, title.size() - name.size());
  for (std::u16string_view separator : kSeparators) {
    if (rest.size() > separator.size() && rest.ends_with(separator)) {
      return rest.substr(0, rest.size() - separator.size());
    }
  }
  return title;
}

// Gmail's titles end with the account, as in "Inbox (3) - me@gmail.com",
// once " - Gmail" is gone.
std::u16string_view StripAccount(std::u16string_view title) {
  const size_t separator = title.rfind(u" - ");
  if (separator == std::u16string_view::npos || separator == 0) {
    return title;
  }
  const std::u16string_view account = title.substr(separator + 3);
  if (account.find(u'@') == std::u16string_view::npos ||
      account.find(u' ') != std::u16string_view::npos) {
    return title;
  }
  return title.substr(0, separator);
}

}  // namespace

std::u16string TidyTabTitle(const std::u16string& title, const GURL& url) {
  std::u16string_view tidy = StripCounter(title);
  if (url.is_valid() && url.SchemeIsHTTPOrHTTPS()) {
    const std::string_view host = url.host();
    for (const SiteName& site : kSiteNames) {
      if (!HostMatches(host, site.host)) {
        continue;
      }
      const std::u16string_view stripped = StripSiteName(tidy, site.name);
      if (stripped.size() != tidy.size()) {
        tidy = stripped;
        if (site.name == u"Gmail") {
          tidy = StripAccount(tidy);
        }
        break;
      }
    }
    for (const SitePrefix& site : kSitePrefixes) {
      if (HostMatches(host, site.host) && tidy.starts_with(site.prefix) &&
          tidy.size() > site.prefix.size()) {
        tidy.remove_prefix(site.prefix.size());
        break;
      }
    }
  }
  tidy = base::TrimWhitespace(tidy, base::TRIM_ALL);
  return tidy.empty() ? title : std::u16string(tidy);
}

}  // namespace rime
