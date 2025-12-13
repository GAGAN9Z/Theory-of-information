#ifdef _WIN32
#include <windows.h>
#endif
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <iostream>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <string>
#include <deque>
#include <unordered_map>
#include <functional>
#include <algorithm>
#include <random>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
using namespace std;

// Преобразование 16-битных чисел
float convert_half_to_float(uint16_t half_val) {
    uint32_t sign_part = (half_val & 0x8000) << 16;
    uint32_t exponent = (half_val >> 10) & 0x1F;
    uint32_t mantissa = half_val & 0x3FF;
    uint32_t result_bits;

    if (exponent == 0) {
        if (mantissa == 0) {
            result_bits = sign_part;
        }
        else {
            exponent = 127 - 14;
            while ((mantissa & 0x400) == 0) {
                mantissa <<= 1;
                exponent--;
            }
            mantissa &= 0x3FF;
            result_bits = sign_part | (exponent << 23) | (mantissa << 13);
        }
    }
    else if (exponent == 31) {
        result_bits = sign_part | 0x7F800000 | (mantissa << 13);
    }
    else {
        exponent = exponent - 15 + 127;
        result_bits = sign_part | (exponent << 23) | (mantissa << 13);
    }

    float float_result;
    memcpy(&float_result, &result_bits, sizeof(float_result));
    return float_result;
}

// Кодирование символов
void encode_character(string& output, uint32_t code_point) {
    if (code_point <= 0x7F) {
        output.push_back((char)code_point);
    }
    else if (code_point <= 0x7FF) {
        output.push_back((char)(0xC0 | ((code_point >> 6) & 0x1F)));
        output.push_back((char)(0x80 | (code_point & 0x3F)));
    }
    else if (code_point <= 0xFFFF) {
        output.push_back((char)(0xE0 | ((code_point >> 12) & 0x0F)));
        output.push_back((char)(0x80 | ((code_point >> 6) & 0x3F)));
        output.push_back((char)(0x80 | (code_point & 0x3F)));
    }
    else {
        output.push_back((char)(0xF0 | ((code_point >> 18) & 0x07)));
        output.push_back((char)(0x80 | ((code_point >> 12) & 0x3F)));
        output.push_back((char)(0x80 | ((code_point >> 6) & 0x3F)));
        output.push_back((char)(0x80 | (code_point & 0x3F)));
    }
}

// Конвертация строки
string convert_string_encoding(const string& input_str) {
    string result_str;
    size_t idx = 0, str_len = input_str.size();

    while (idx < str_len) {
        if (input_str[idx] == '\\' && idx + 5 < str_len && input_str[idx + 1] == 'u') {
            string hex_code = input_str.substr(idx + 2, 4);
            uint32_t char_value = stoul(hex_code, nullptr, 16);
            encode_character(result_str, char_value);
            idx += 6;
        }
        else {
            result_str.push_back(input_str[idx]);
            idx++;
        }
    }
    return result_str;
}

// Обработка текста
string process_input_text(const string& input_str) {
    string processed_result;
    const unsigned char* char_ptr = (const unsigned char*)input_str.data();
    size_t position = 0;

    while (position < input_str.size()) {
        unsigned char current_char = char_ptr[position];
        uint32_t char_code = 0;

        if (current_char < 0x80) {
            char_code = current_char;
            position++;
        }
        else if ((current_char >> 5) == 0x6 && position + 1 < input_str.size()) {
            unsigned char next_char = char_ptr[position + 1];
            char_code = ((current_char & 0x1F) << 6) | (next_char & 0x3F);
            position += 2;
        }
        else {
            position++;
            continue;
        }

        // Приведение к нижнему регистру
        if (char_code >= 0x410 && char_code <= 0x42F) {
            char_code += 32;
        }
        else if (char_code == 0x401) {
            char_code = 0x451;
        }

        // Фильтрация допустимых символов
        if ((char_code >= 0x430 && char_code <= 0x44F) || char_code == 0x451 ||
            char_code == 0x0020 || char_code == 0x002E || char_code == 0x002C ||
            char_code == 0x0021 || char_code == 0x003F) {
            encode_character(processed_result, char_code);
        }
    }

    return processed_result;
}

// Чтение данных модели
unordered_map<string, vector<pair<string, float>>> read_model_data(const string& filename) {
#ifdef _WIN32
    HANDLE file_handle = CreateFileA(filename.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file_handle == INVALID_HANDLE_VALUE) {
        cerr << "Ошибка: не удалось открыть файл " << filename << endl;
        exit(1);
    }

    LARGE_INTEGER file_size_info;
    if (!GetFileSizeEx(file_handle, &file_size_info) || file_size_info.QuadPart == 0) {
        CloseHandle(file_handle);
        cerr << "Ошибка: не удалось получить размер файла " << filename << endl;
        exit(1);
    }

    size_t file_size = (size_t)file_size_info.QuadPart;
    HANDLE mapping_handle = CreateFileMappingA(file_handle, NULL, PAGE_READONLY, 0, 0, NULL);

    if (!mapping_handle) {
        CloseHandle(file_handle);
        cerr << "Ошибка: не удалось создать отображение файла " << filename << endl;
        exit(1);
    }

    const char* file_data = (const char*)MapViewOfFile(mapping_handle, FILE_MAP_READ, 0, 0, 0);

    if (!file_data) {
        CloseHandle(mapping_handle);
        CloseHandle(file_handle);
        cerr << "Ошибка: не удалось отобразить файл " << filename << endl;
        exit(1);
    }
#else
    int file_descriptor = open(filename.c_str(), O_RDONLY);
    if (file_descriptor == -1) {
        cerr << "Ошибка: не удалось открыть файл " << filename << endl;
        exit(1);
    }

    struct stat file_stats;
    if (fstat(file_descriptor, &file_stats) == -1 || file_stats.st_size == 0) {
        close(file_descriptor);
        cerr << "Ошибка: не удалось получить информацию о файле " << filename << endl;
        exit(1);
    }

    size_t file_size = (size_t)file_stats.st_size;
    const char* file_data = (const char*)mmap(nullptr, file_size, PROT_READ, MAP_PRIVATE, file_descriptor, 0);

    if (file_data == MAP_FAILED) {
        close(file_descriptor);
        cerr << "Ошибка: не удалось выполнить mmap для файла " << filename << endl;
        exit(1);
    }
#endif

    const char* current_pos = file_data;
    const char* end_pos = file_data + file_size;
    unordered_map<string, vector<pair<string, float>>> model_storage;
    model_storage.reserve(100000);

    auto extract_quoted_string = [&](const char*& iterator)->string {
        ++iterator;
        const char* start_pos = iterator;
        string extracted_string;

        while (iterator < end_pos) {
            if (*iterator == '\\') {
                extracted_string.append(start_pos, iterator - start_pos);
                if (iterator + 1 < end_pos) {
                    extracted_string.push_back(*iterator);
                    extracted_string.push_back(*(iterator + 1));
                    iterator += 2;
                    start_pos = iterator;
                }
                else {
                    ++iterator;
                    start_pos = iterator;
                }
            }
            else if (*iterator == '"') {
                extracted_string.append(start_pos, iterator - start_pos);
                ++iterator;
                return extracted_string;
            }
            else {
                ++iterator;
            }
        }

        return extracted_string;
        };

    auto skip_until_char = [&](char target_char) {
        while (current_pos < end_pos && *current_pos != target_char) ++current_pos;
        };

    while (true) {
        skip_until_char('"');
        if (current_pos >= end_pos) break;

        string raw_context = extract_quoted_string(current_pos);
        if (raw_context.empty() && current_pos >= end_pos) break;
        string processed_context = convert_string_encoding(raw_context);

        skip_until_char('{');
        if (current_pos >= end_pos) break;
        ++current_pos;

        while (current_pos < end_pos) {
            while (current_pos < end_pos && (unsigned char)*current_pos <= 32) ++current_pos;
            if (current_pos >= end_pos) break;

            if (*current_pos == '}') {
                ++current_pos;
                break;
            }

            if (*current_pos != '"') {
                skip_until_char('"');
                if (current_pos >= end_pos) break;
            }

            string raw_key = extract_quoted_string(current_pos);
            string processed_key = convert_string_encoding(raw_key);

            while (current_pos < end_pos && *current_pos != ':') ++current_pos;
            if (current_pos >= end_pos) break;
            ++current_pos;

            while (current_pos < end_pos && (unsigned char)*current_pos <= 32) ++current_pos;

            const char* number_start = current_pos;
            while (current_pos < end_pos && isdigit((unsigned char)*current_pos)) ++current_pos;

            if (number_start == current_pos) break;

            uint32_t numeric_value = 0;
            for (const char* digit_ptr = number_start; digit_ptr < current_pos; ++digit_ptr) {
                numeric_value = numeric_value * 10u + (uint32_t)(*digit_ptr - '0');
            }

            uint16_t half_precision = (uint16_t)numeric_value;
            float probability_value = convert_half_to_float(half_precision);

            auto& entry_list = model_storage[processed_context];
            entry_list.emplace_back(std::move(processed_key), probability_value);

            while (current_pos < end_pos && (unsigned char)*current_pos <= 32) ++current_pos;
            if (current_pos < end_pos && *current_pos == ',') {
                ++current_pos;
                continue;
            }
            if (current_pos < end_pos && *current_pos == '}') {
                ++current_pos;
                break;
            }
        }
    }

#ifdef _WIN32
    UnmapViewOfFile(file_data);
    CloseHandle(mapping_handle);
    CloseHandle(file_handle);
#else
    munmap((void*)file_data, file_size);
    close(file_descriptor);
#endif

    return model_storage;
}

// Получение последних символов
string get_last_characters(const string& input_string, int count) {
    vector<string> characters;
    const unsigned char* char_ptr = (const unsigned char*)input_string.data();
    size_t position = 0, string_length = input_string.size();

    while (position < string_length) {
        unsigned char current_char = char_ptr[position];
        size_t char_length = 1;

        if ((current_char & 0x80) == 0) {
            char_length = 1;
        }
        else if ((current_char & 0xE0) == 0xC0) {
            char_length = 2;
        }
        else if ((current_char & 0xF0) == 0xE0) {
            char_length = 3;
        }
        else if ((current_char & 0xF8) == 0xF0) {
            char_length = 4;
        }

        if (position + char_length > string_length) break;

        characters.emplace_back(input_string.substr(position, char_length));
        position += char_length;
    }

    string result_context;
    int start_index = max(0, (int)characters.size() - count);
    for (int j = start_index; j < (int)characters.size(); j++) {
        result_context += characters[j];
    }
    return result_context;
}

// Выбор следующего элемента
static const string& select_next_element(const vector<pair<string, float>>& options, float temp_value) {
    static const string EMPTY_STRING;
    if (options.empty()) return EMPTY_STRING;

    static thread_local std::mt19937 random_generator((unsigned)time(nullptr));
    float adjusted_temp = max(temp_value, 0.01f);
    float inverse_exponent = 1.0f / adjusted_temp;
    size_t option_count = options.size();

    static thread_local vector<float> cumulative_sum;
    cumulative_sum.assign(option_count, 0.0f);

    float total_weight = 0.0f;
    for (size_t i = 0; i < option_count; ++i) {
        float weight_value = std::pow(options[i].second, inverse_exponent);
        total_weight += weight_value;
        cumulative_sum[i] = total_weight;
    }

    if (total_weight <= 0.0f) return options.back().first;

    std::uniform_real_distribution<float> distribution(0.0f, total_weight);
    float random_value = distribution(random_generator);

    auto upper_bound_it = std::upper_bound(cumulative_sum.begin(), cumulative_sum.end(), random_value);
    size_t selected_index = (upper_bound_it == cumulative_sum.end()) ?
        (option_count - 1) : (size_t)(upper_bound_it - cumulative_sum.begin());

    return options[selected_index].first;
}

// Генерация текста
string create_text_output(const unordered_map<string, vector<pair<string, float>>>& model_storage,
    string initial_text, int context_size, int output_length, float temp_value) {
    string generated_text = initial_text;
    vector<size_t> character_positions;
    character_positions.reserve(generated_text.size() / 2 + 8);

    for (size_t i = 0; i < generated_text.size(); ++i) {
        unsigned char c = (unsigned char)generated_text[i];
        if ((c & 0xC0) != 0x80) character_positions.push_back(i);
    }

    for (int iteration = 0; iteration < output_length; ++iteration) {
        bool element_found = false;
        const string* selected_element = nullptr;

        for (int k = context_size; k >= 1; --k) {
            string current_context;
            if ((int)character_positions.size() >= k) {
                size_t start_position = character_positions[character_positions.size() - k];
                current_context = generated_text.substr(start_position);
            }
            else {
                current_context = generated_text;
            }

            auto context_it = model_storage.find(current_context);
            if (context_it != model_storage.end() && !context_it->second.empty()) {
                const string& next_char = select_next_element(context_it->second, temp_value);
                if (next_char.empty()) {
                    element_found = false;
                    break;
                }
                selected_element = &next_char;
                element_found = true;
                break;
            }
        }

        if (!element_found || !selected_element) break;

        const string& next_element = *selected_element;
        size_t base_position = generated_text.size();
        generated_text += next_element;

        for (size_t j = 0; j < next_element.size(); ++j) {
            unsigned char c = (unsigned char)next_element[j];
            if ((c & 0xC0) != 0x80) character_positions.push_back(base_position + j);
        }
    }

    return generated_text;
}

// Основная функция
int main(int arg_count, char* arg_values[]) {
    srand(time(nullptr));

#ifdef _WIN32
    SetConsoleOutputCP(65001);
    SetConsoleCP(65001);
#endif

    setlocale(LC_ALL, "ru_RU.UTF-8");

    if (arg_count < 2) {
        cerr << "Использование: ./текстовый_генератор \"начальный_текст\" [--контекст N] [--длина L] [--температура T]\n";
        return 1;
    }

    string starting_text = arg_values[1];

#ifdef _WIN32
    auto convert_to_utf8 = [](const string& source) {
        if (source.empty()) return string();
        int wide_length = MultiByteToWideChar(1251, 0, source.c_str(), -1, nullptr, 0);
        wstring wide_string(wide_length, 0);
        MultiByteToWideChar(1251, 0, source.c_str(), -1, &wide_string[0], wide_length);
        int utf8_length = WideCharToMultiByte(CP_UTF8, 0, wide_string.c_str(), -1, nullptr, 0, nullptr, nullptr);
        string utf8_string(utf8_length, 0);
        WideCharToMultiByte(CP_UTF8, 0, wide_string.c_str(), -1, &utf8_string[0], utf8_length, nullptr, nullptr);
        if (!utf8_string.empty() && utf8_string.back() == '\0') utf8_string.pop_back();
        return utf8_string;
        };

    starting_text = convert_to_utf8(starting_text);
#endif

    cerr << "Исходные байты: ";
    for (unsigned char c : starting_text)
        cerr << hex << setw(2) << setfill('0') << (int)c << " ";
    cerr << endl;

    starting_text = process_input_text(starting_text);
    cerr << "Текст после обработки: " << starting_text << endl;

    int context_window = 5, max_length = 200;
    float generation_temp = 1;

    for (int i = 2; i < arg_count; i++) {
        string current_arg = arg_values[i];
        if (current_arg == "--n" && i + 1 < arg_count) {
            context_window = stoi(arg_values[++i]);
        }
        else if (current_arg == "--len" && i + 1 < arg_count) {
            max_length = stoi(arg_values[++i]);
        }
        else if (current_arg == "--temp" && i + 1 < arg_count) {
            generation_temp = stof(arg_values[++i]);
        }
    }

    string model_filename = "knowledge_" + to_string(context_window) + ".json";
    cout << "Загрузка " << model_filename << endl;
    auto language_model = read_model_data(model_filename);
    cout << "Загружено контекстов: " << language_model.size() << endl;

    string output_text = create_text_output(language_model, starting_text, context_window, max_length, generation_temp);
    cout << "\nСгенерированный текст: \n" << output_text << endl;

    return 0;
}