#include "yengine_utf16_test_support.hpp"
#include "opensim/script/yengine_continuation.hpp"
#include <iostream>
using namespace utf16_test;

std::span<const std::uint8_t> bytes(const std::string &s) {
    return {reinterpret_cast<const std::uint8_t *>(s.data()), s.size()};
}

int main(int argc, char **argv) {
    for (const std::string platform : {"windows", "linux"})
    for (const std::string name : {"global_assignment", "local_assignment", "global_initializer"}) {
        const auto text = read(std::filesystem::path(argv[1]) / platform / name / "original.yobj");
        auto o = decode_yengine_object_code(bytes(text));
        auto m = analyze_yengine_continuations(*o);
        std::cout << "CASE " << platform << "/" << name << '\n';
        for (auto &[n, v] : m.methods) {
            std::cout << n << " supported=" << v.supported << " error=" << v.error << '\n';
            for (auto &s : v.slots) {
                std::cout << "slot " << s.index << " name=" << s.name << " type=" << s.type << " role=" << int(s.role)
                          << " store=" << int(s.storage) << ":" << s.number << '\n';
                for (size_t i = 0; i < s.definitions.size(); ++i) {
                    std::cout << " def " << s.definition_records[i] << " at " << s.definitions[i].line << ":"
                              << s.definitions[i].column << '\n';
                    if (n == "default state_entry") {
                        const auto &body = o->methods.at(n);
                        for (size_t j = s.definition_records[i] > 7 ? s.definition_records[i] - 7 : 0;
                             j <= s.definition_records[i]; ++j) {
                            const auto &record = body.records[j];
                            std::cout << "  rec " << j << " kind=" << int(record.kind)
                                      << " op=" << (record.opcode ? int(*record.opcode) : -1) << " at "
                                      << record.location.line << ":" << record.location.column;
                            for (auto &x : record.strings)
                                std::cout << " str=" << x;
                            for (auto x : record.integers)
                                std::cout << " int=" << x;
                            std::cout << '\n';
                        }
                    }
                }
            }
            for (auto &[c, k] : v.calls)
                std::cout << "call " << c << " kind=" << int(k.kind) << " target=" << k.callee
                          << " label=" << k.label_record << " resume=" << k.resume_record << " at " << k.location.line
                          << ":" << k.location.column << '\n';
        }
    }
}
