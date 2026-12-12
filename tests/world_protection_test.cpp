#include "openxzuff/sys/world_protection.hpp"
#include <cstdlib>
#include <iostream>
#include <string_view>

namespace {
using namespace openxzuff::sys::xwp;
void require(bool condition, std::string_view message) {
    if (!condition) { std::cerr << "FAIL: " << message << '\n'; std::exit(1); }
}
class TestTrust final : public TrustProvider {
public:
    bool signature_valid{true};
    bool import_allowed{true};
    bool creator_authenticated{true};
    bool verify_manifest_signature(const WorldManifest&) const override { return signature_valid; }
    bool authorize_import(const WorldManifest&, std::string_view) const override { return import_allowed; }
    bool is_authenticated_creator(std::string_view) const override { return creator_authenticated; }
};
}

int main() {
    constexpr std::string_view creator = "11111111-1111-4111-8111-111111111111";
    constexpr std::string_view original = "22222222-2222-4222-8222-222222222222";
    constexpr std::string_view copy_id = "33333333-3333-4333-8333-333333333333";
    constexpr std::string_view device = "44444444-4444-4444-8444-444444444444";
    WorldManifest real{std::string{original}, std::string{creator}, {},
        WorldStatus::Real, "Creative", {12, 12, 16}, "test-signature"};
    TestTrust trust;

    require(is_valid_uuid(original), "canonical UUID accepted");
    require(!is_valid_uuid("not-a-uuid"), "malformed UUID rejected");
    require(is_valid_manifest(real), "valid Real manifest accepted");
    require(verify_import(real, device, trust) == ImportResult::Allowed,
            "authorized signed Real World imports");

    trust.import_allowed = false;
    require(verify_import(real, device, trust) == ImportResult::Unauthorized,
            "import without creator authorization denied");
    trust.import_allowed = true;
    trust.signature_valid = false;
    require(verify_import(real, device, trust) == ImportResult::InvalidSignature,
            "invalid signature rejected");
    trust.signature_valid = true;

    WorldManifest copy;
    require(make_copy_manifest(real, std::string{copy_id}, copy), "copy manifest generated");
    require(copy.status == WorldStatus::Copy, "copy status assigned");
    require(copy.world_uuid == copy_id, "copy gets new UUID");
    require(copy.original_uuid == original, "copy retains original UUID");
    require(copy.signature.empty(), "copy must be re-signed");

    WorldManifest second_copy;
    const std::string second_id{"55555555-5555-4555-8555-555555555555"};
    copy.signature = "re-signed-copy";
    require(make_copy_manifest(copy, second_id, second_copy), "copy of copy generated");
    require(second_copy.original_uuid == original, "copy chain retains root UUID");

    require(can_edit_manifest(real, trust), "authenticated creator can edit");
    trust.creator_authenticated = false;
    require(!can_edit_manifest(real, trust), "non-creator cannot edit");
    require(status_name(WorldStatus::Real) == "Real", "Real status name");
    require(status_name(WorldStatus::Copy) == "Copy", "Copy status name");
    std::cout << "XWP world protection tests: PASS\n";
    return 0;
}
