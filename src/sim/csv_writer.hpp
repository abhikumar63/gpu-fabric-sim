#pragma once
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace fabric {

// Deliberately minimal: no escaping/quoting logic because every field we
// write is a plain number or identifier, never free text. If a future
// column needs a string with commas, add proper quoting then.
class CsvWriter {
public:
    explicit CsvWriter(const std::string& path, std::vector<std::string> header)
        : out_(path) {
        if (!out_) throw std::runtime_error("could not open CSV output: " + path);
        for (size_t i = 0; i < header.size(); ++i) {
            out_ << header[i];
            if (i + 1 < header.size()) out_ << ",";
        }
        out_ << "\n";
    }

    void row(std::initializer_list<std::string> fields) {
        size_t i = 0, n = fields.size();
        for (const auto& f : fields) {
            out_ << f;
            if (++i < n) out_ << ",";
        }
        out_ << "\n";
    }

private:
    std::ofstream out_;
};

}  // namespace fabric
