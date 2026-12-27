// upf's register function: what Layout Engine calls at startup.

#include <le/extension.hpp>

// Fails the build if Layout Engine's extension API moves on: the changelog in
// docs/EXTENSION_SDK.md says what to change.
static_assert(LE_EXTENSION_API_VERSION == 1, "upf targets extension API v1");

// Every object is made by a UPF command, which checks it, and read straight
// from the database, so there is nothing to register or keep up to date.
void le_ext_upf_register(le::ext::Registry &) {}
