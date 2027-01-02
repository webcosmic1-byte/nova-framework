// ============================================================
//  nova::Reflect + nova::Serialize — chhota example
//  Build: cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON && cmake --build build
//  Run:   ./build/example_reflect_demo
// ============================================================

#include <nova/Reflect.hpp>
#include <nova/Serialize.hpp>

#include <iostream>

// struct usi namespace me hai, to macro bhi usi namespace me
namespace demo {

struct User {
    int id = 0;
    std::string name;
    std::string email;
    bool active = false;
};

NOVA_REFLECT(User, (int, id), (std::string, name), (std::string, email), (bool, active))

} // namespace demo

int main()
{
    demo::User user;
    user.id = 7;
    user.name = "Aarav";
    user.email = "aarav@example.in";
    user.active = true;

    // ---- 1. fields ka naam / type / offset ----
    std::cout << "Fields of demo::User:\n";
    for (const nova::Reflect::FieldInfo& field : nova::Reflect::fields<demo::User>()) {
        std::cout << "  " << field.name << " : " << field.typeName
                  << "  (offset " << field.offset << ", size " << field.size << ")\n";
    }
    std::cout << "  fieldCount = " << nova::Reflect::fieldCount<demo::User>() << "\n";
    std::cout << "  hasField(\"email\") = "
              << (nova::Reflect::hasField<demo::User>("email") ? "true" : "false") << "\n\n";

    // ---- 2. struct -> Json ----
    const nova::Json json = nova::Reflect::toJson(user);
    std::cout << "toJson        : " << json.dump() << "\n";
    std::cout << "toJsonString  :\n" << nova::Serialize::toJsonString(user, 2) << "\n\n";

    // ---- 3. Json -> struct ----
    const demo::User back = nova::Reflect::fromJson<demo::User>(json);
    std::cout << "fromJson      : id=" << back.id << " name=" << back.name
              << " active=" << (back.active ? "true" : "false") << "\n\n";

    // ---- 4. ek field padho / likho ----
    std::cout << "getField(id)  : " << nova::Reflect::getField(user, "id").toInt() << "\n";
    nova::Reflect::setField(user, "name", nova::Json("Meera"));
    std::cout << "setField(name): " << user.name << "\n\n";

    // ---- 5. MessagePack round trip ----
    const std::string packed = nova::Serialize::toMessagePack(user);
    const demo::User unpacked = nova::Serialize::fromMessagePack<demo::User>(packed);
    std::cout << "MessagePack   : " << packed.size() << " bytes, name=" << unpacked.name << "\n";

    // ---- 6. CBOR + binary + versioned envelope ----
    const std::string cbor = nova::Serialize::toCbor(user);
    const demo::User fromCbor = nova::Serialize::fromCbor<demo::User>(cbor);
    std::cout << "CBOR          : " << cbor.size() << " bytes, name=" << fromCbor.name << "\n";

    const std::string binary = nova::Serialize::toBinary(user);
    const demo::User fromBinary = nova::Serialize::fromBinary<demo::User>(binary);
    std::cout << "Binary        : " << binary.size() << " bytes, name=" << fromBinary.name << "\n";

    const nova::Json envelope = nova::Serialize::toEnvelope(user, 1);
    std::cout << "Envelope      : " << envelope.dump() << "\n";
    const demo::User fromEnvelope = nova::Serialize::fromEnvelope<demo::User>(envelope);
    std::cout << "fromEnvelope  : name=" << fromEnvelope.name << "\n\n";

    // ---- 7. equals / diffFields ----
    demo::User other = user;
    other.email = "meera@example.in";
    std::cout << "equals        : " << (nova::Serialize::equals(user, other) ? "true" : "false") << "\n";
    std::cout << "diffFields    :";
    for (const std::string& name : nova::Serialize::diffFields(user, other)) std::cout << " " << name;
    std::cout << "\n";

    return 0;
}
