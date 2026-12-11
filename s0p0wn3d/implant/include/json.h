#pragma once
#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// Echappe une chaine pour l'inserer dans un corps JSON.
std::string json_escape(const std::string& value);

// Retourne la valeur de `key` si c'est une chaine, sinon std::nullopt.
std::optional<std::string> json_get_string(const std::string& json,
                                           const std::string& key);

// Constructeur de corps JSON : chaque valeur est echappee par dump(), donc
// il est impossible d'oublier l'echappement en ajoutant un champ.
//
// Deux types sont supportes :
//   - add(key, string)  -> "key":"valeur echappee"
//   - add_int(key, int) -> "key":123 (sans guillemets)
// Un champ entier n'est PAS echappe : c'est un litteral JSON.
class JsonObject {
public:
    JsonObject& add(const std::string& key, const std::string& value) {
        fields_.push_back(Field{key, value, false});
        return *this;
    }

    JsonObject& add_int(const std::string& key, long long value) {
        fields_.push_back(Field{key, std::to_string(value), true});
        return *this;
    }

    std::string dump() const {
        std::string out = "{";
        for (size_t i = 0; i < fields_.size(); ++i) {
            if (i > 0) out += ',';
            const Field& f = fields_[i];
            out += "\"" + json_escape(f.key) + "\":";
            if (f.is_int) {
                out += f.value;
            } else {
                out += "\"" + json_escape(f.value) + "\"";
            }
        }
        return out + "}";
    }

private:
    struct Field {
        std::string key;
        std::string value;
        bool is_int;
    };
    std::vector<Field> fields_;
};