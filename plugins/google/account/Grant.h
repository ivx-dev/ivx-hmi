// The person's sign-in at Google, as Nina's setup writes it: google-token.json. Its secrets are in no log and in no error.
#pragma once

#include <optional>
#include <string>
#include <vector>

namespace ivx::google {

struct Grant {
    std::string client, secret, refresh;
    std::vector<std::string> scopes;  // empty: an older setup's file, which does not say; Google does
    std::string project;              // the person's own, that the calls count on; may be empty

    bool allows(const std::string& scope) const;  // that one, or what begins with it (".readonly")
    bool operator==(const Grant& o) const {
        return client == o.client && secret == o.secret && refresh == o.refresh && scopes == o.scopes && project == o.project;
    }
};

// Nothing: it is no sign-in.
std::optional<Grant> grant(const std::string& text);

// What the person chose in the setup, beside it: google-token-services.json. Nobody chose: all of them.
bool chosen(const std::string& text, const std::string& service);

}  // namespace ivx::google
