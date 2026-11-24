#include <iostream>

#include "dronesim/message.hpp"

// The sender. Later: a generator thread (50 Hz) and a transmit thread,
// connected by a BoundedQueue<Message>.
int main() {
    std::cout << "drone_sim: sender\n"
              << "sizeof(Message) = " << sizeof(dronesim::Message)
              << " bytes in memory (the packet on the wire will be 17)\n";
    return 0;
}
