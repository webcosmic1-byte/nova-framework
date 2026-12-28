// ============================================================
//  nova::Game net — chhota example
//  (NetAddress, UdpSocket loopback, ReliableChannel, SnapshotBuffer interpolation)
//  Build: cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON && cmake --build build
//  Run:   ./build/example_game_net_example
// ============================================================

#include <nova/Game.hpp>

#include <chrono>
#include <cstdint>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

namespace {

std::vector<std::uint8_t> toBytes(const std::string& text)
{
    return std::vector<std::uint8_t>(text.begin(), text.end());
}

// snapshot ko console par — kaunsi entity kahan hai
void printSnapshot(const nova::Snapshot& snapshot, const std::string& title)
{
    std::cout << title << " (time = " << snapshot.time << ", tick = " << snapshot.tick
              << ", entities = " << snapshot.size() << ")\n";
    for (const nova::SnapshotEntity& entity : snapshot.entities) {
        std::cout << "  entity " << entity.id << ": pos = (" << entity.position.x << ", "
                  << entity.position.y << ")  vel = (" << entity.velocity.x << ", "
                  << entity.velocity.y << ")  value = " << entity.value << "\n";
    }
}

} // namespace

int main()
{
    // ---- 1. NetAddress ----
    const nova::NetAddress address("127.0.0.1", 7777);
    std::cout << "NetAddress       : " << address.toString()
              << " (valid = " << address.valid() << ")\n";
    nova::NetAddress parsed;
    const bool parsedOk = nova::NetAddress::parse("10.0.0.5:9000", parsed);
    std::cout << "NetAddress::parse: " << (parsedOk ? parsed.toString() : "fail") << "\n";

    // ---- 2. do UDP sockets loopback par (port 0 = OS port deta hai) ----
    nova::UdpSocket server;
    nova::UdpSocket client;
    if (!server.bind("127.0.0.1", 0) || !client.bind("127.0.0.1", 0)) {
        std::cout << "bind fail: " << server.lastError() << "\n";
        return 1;
    }
    std::cout << "server port      : " << server.localPort() << " (" << server.localHost()
              << ")\n";
    std::cout << "client port      : " << client.localPort() << "\n";

    const nova::NetAddress serverAddress = nova::NetAddress::localhost(server.localPort());
    const nova::NetAddress clientAddress = nova::NetAddress::localhost(client.localPort());

    client.sendTo("hello udp", serverAddress);
    client.sendTo(std::string("second datagram"), serverAddress);

    // non-blocking recv: deadline wala loop (kabhi block nahi karta)
    std::vector<std::string> received;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while (received.size() < 2 && std::chrono::steady_clock::now() < deadline) {
        std::string text;
        nova::NetAddress from;
        if (server.recvFrom(text, from)) {
            std::cout << "server ko mila   : \"" << text << "\" se " << from.toString() << "\n";
            received.push_back(text);
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }

    // ---- 3. ReliableChannel usi socket pair par ----
    nova::ReliableChannel serverChannel([&server, &clientAddress](
                                            const std::vector<std::uint8_t>& packet) {
        server.sendTo(packet.data(), packet.size(), clientAddress);
    });
    nova::ReliableChannel clientChannel([&client, &serverAddress](
                                            const std::vector<std::uint8_t>& packet) {
        client.sendTo(packet.data(), packet.size(), serverAddress);
    });

    clientChannel.send("reliable: one");
    clientChannel.send("reliable: two");
    clientChannel.send("reliable: three");

    std::vector<std::string> delivered;
    const auto netDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while (delivered.size() < 3 && std::chrono::steady_clock::now() < netDeadline) {
        clientChannel.poll(0.02f);
        serverChannel.poll(0.02f);

        std::string text;
        nova::NetAddress from;
        while (server.recvFrom(text, from)) serverChannel.onPacket(toBytes(text), delivered);
        while (client.recvFrom(text, from)) clientChannel.onPacket(toBytes(text), delivered);

        if (delivered.size() < 3) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    std::cout << "reliable channel : " << delivered.size() << " message in-order mile\n";
    for (const std::string& message : delivered) std::cout << "  \"" << message << "\"\n";
    std::cout << "client pending   : " << clientChannel.pendingCount()
              << " (0 = sab acked), resent = " << clientChannel.resentPackets()
              << ", duplicates = " << serverChannel.duplicatePackets() << "\n";

    // ---- 4. ReliableChannel bina socket ke (packet loss simulate) ----
    std::vector<std::vector<std::uint8_t>> wire;
    nova::ReliableChannel sender([&wire](const std::vector<std::uint8_t>& packet) {
        wire.push_back(packet);
    });
    sender.send("yeh packet gir jaayega");
    std::cout << "wire par packet  : " << wire.size() << " -> packet gira do\n";
    wire.clear();                              // loss!

    sender.poll(0.05f);
    std::cout << "0.05s baad       : wire = " << wire.size() << ", resent = "
              << sender.resentPackets() << " (timeout abhi nahi hua)\n";
    sender.poll(0.20f);
    std::cout << "0.25s baad       : wire = " << wire.size() << ", resent = "
              << sender.resentPackets() << " (timeout par dobara bheja)\n";

    nova::ReliableChannel receiver;
    std::vector<std::string> got;
    for (const std::vector<std::uint8_t>& packet : wire) receiver.onPacket(packet, got);
    std::cout << "receiver ko      : " << got.size() << " message";
    if (!got.empty()) std::cout << " -> \"" << got[0] << "\"";
    std::cout << "\n";

    // ---- 5. Snapshot + SnapshotBuffer interpolation ----
    nova::SnapshotBuffer buffer(32);
    nova::Snapshot first;
    first.time = 1.0;
    first.tick = 10;
    nova::SnapshotEntity hero;
    hero.id = 7;
    hero.position = nova::Vec2(0.0f, 0.0f);
    hero.velocity = nova::Vec2(10.0f, 0.0f);
    hero.value = 100.0f;
    first.set(hero);
    buffer.add(first);

    nova::Snapshot second;
    second.time = 2.0;
    second.tick = 20;
    hero.position = nova::Vec2(20.0f, 10.0f);
    hero.value = 60.0f;
    second.set(hero);
    buffer.add(second);

    printSnapshot(buffer.sample(1.0), "sample(1.0)  [clamp]      ");
    printSnapshot(buffer.sample(1.5), "sample(1.5)  [lerp]       ");
    printSnapshot(buffer.sample(2.0), "sample(2.0)  [latest]     ");
    printSnapshot(buffer.sample(2.1), "sample(2.1)  [extrapolate]");
    printSnapshot(buffer.sample(9.0), "sample(9.0)  [limit par ruk gaya]");
    std::cout << "extrapolation limit: " << buffer.extrapolationLimit() << " s\n";

    // snapshot ko bytes me bhejo aur wapas padho (network par yahi jaata hai)
    const std::vector<std::uint8_t> snapshotBytes = second.toBytes();
    nova::Snapshot back;
    const bool snapshotOk = nova::Snapshot::fromBytes(snapshotBytes, back);
    std::cout << "snapshot bytes   : " << snapshotBytes.size() << " byte, fromBytes = "
              << (snapshotOk ? "ok" : "fail");
    if (snapshotOk) std::cout << ", tick = " << back.tick;
    std::cout << "\n";

    server.close();
    client.close();
    std::cout << "sockets band     : server open = " << server.isOpen()
              << ", client open = " << client.isOpen() << "\n";

    return 0;
}
