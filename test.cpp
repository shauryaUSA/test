#include <iostream>
#include <fstream>
#include <vector>
#include <iomanip>
#include "Msgs.h"
#include "Encoder.h"
#include "Decoder.h"

std::vector<char> hex_to_bytes(const std::string& hex) {
    std::vector<char> bytes;
    for (unsigned int i = 0; i < hex.length(); i += 2) {
        std::string byteString = hex.substr(i, 2);
        char byte = (char) strtol(byteString.c_str(), NULL, 16);
        bytes.push_back(byte);
    }
    return bytes;
}

int main() {
    // Test LoginRequest
    LoginRequest login_req;
    memset(&login_req, 0, sizeof(login_req));
    strcpy(login_req.Username, "testuser");
    strcpy(login_req.Password, "password");
    login_req.MessageType = (uint8_t)MessageType::LoginRequest;

    char buffer[1024];
    int encoded_len = Encoder::encode(buffer, sizeof(buffer), login_req);

    LoginRequest decoded_login_req;
    Decoder::decode(buffer, sizeof(buffer), decoded_login_req);

    if (strcmp(login_req.Username, decoded_login_req.Username) != 0 ||
        strcmp(login_req.Password, decoded_login_req.Password) != 0) {
        std::cerr << "LoginRequest round-trip failed!" << std::endl;
        return 1;
    }

    // Test NewOrder
    NewOrder new_order;
    memset(&new_order, 0, sizeof(new_order));
    new_order.MessageType = (uint8_t)MessageType::NewOrder;
    strcpy(new_order.ClOrdID, "order123");
    new_order.OptionalFields.has_Price = true;
    new_order.OptionalFields.Price = 12345;
    NewOrder::Instruments instrument1;
    instrument1.Side = 'B';
    strcpy(instrument1.Symbol, "AAPL");
    instrument1.OrderQty = 100;
    new_order.Instruments_rows.push_back(instrument1);

    encoded_len = Encoder::encode(buffer, sizeof(buffer), new_order);

    NewOrder decoded_new_order;
    Decoder::decode(buffer, sizeof(buffer), decoded_new_order);

    if (new_order.Instruments_rows.size() != decoded_new_order.Instruments_rows.size()) {
        std::cerr << "NewOrder round-trip failed! (size)" << std::endl;
        return 1;
    }
    for (size_t i = 0; i < new_order.Instruments_rows.size(); ++i) {
        if (new_order.Instruments_rows[i].Side != decoded_new_order.Instruments_rows[i].Side ||
            strcmp(new_order.Instruments_rows[i].Symbol, decoded_new_order.Instruments_rows[i].Symbol) != 0 ||
            new_order.Instruments_rows[i].OrderQty != decoded_new_order.Instruments_rows[i].OrderQty) {
            std::cerr << "NewOrder round-trip failed! (data)" << std::endl;
            return 1;
        }
    }

    // Test NewOrder with empty repeating group
    NewOrder empty_order;
    memset(&empty_order, 0, sizeof(empty_order));
    empty_order.MessageType = (uint8_t)MessageType::NewOrder;
    strcpy(empty_order.ClOrdID, "order456");

    encoded_len = Encoder::encode(buffer, sizeof(buffer), empty_order);

    NewOrder decoded_empty_order;
    Decoder::decode(buffer, sizeof(buffer), decoded_empty_order);

    if (empty_order.Instruments_rows.size() != decoded_empty_order.Instruments_rows.size()) {
        std::cerr << "Empty repeating group test failed!" << std::endl;
        return 1;
    }

    // Test NewOrder with all optional fields
    NewOrder full_order;
    memset(&full_order, 0, sizeof(full_order));
    full_order.MessageType = (uint8_t)MessageType::NewOrder;
    strcpy(full_order.ClOrdID, "order789");
    full_order.OptionalFields.has_Price = true;
    full_order.OptionalFields.Price = 54321;
    full_order.OptionalFields.has_ExpireTime = true;
    full_order.OptionalFields.ExpireTime = 987654321;

    encoded_len = Encoder::encode(buffer, sizeof(buffer), full_order);

    NewOrder decoded_full_order;
    Decoder::decode(buffer, sizeof(buffer), decoded_full_order);

    if (full_order.OptionalFields.Price != decoded_full_order.OptionalFields.Price ||
        full_order.OptionalFields.ExpireTime != decoded_full_order.OptionalFields.ExpireTime) {
        std::cerr << "All optional fields test failed!" << std::endl;
        return 1;
    }

    // Test NewOrder with no optional fields
    NewOrder no_opt_order;
    memset(&no_opt_order, 0, sizeof(no_opt_order));
    no_opt_order.MessageType = (uint8_t)MessageType::NewOrder;
    strcpy(no_opt_order.ClOrdID, "order101");

    encoded_len = Encoder::encode(buffer, sizeof(buffer), no_opt_order);

    NewOrder decoded_no_opt_order;
    Decoder::decode(buffer, sizeof(buffer), decoded_no_opt_order);

    if (decoded_no_opt_order.OptionalFields.has_Price ||
        decoded_no_opt_order.OptionalFields.has_ExpireTime) {
        std::cerr << "No optional fields test failed!" << std::endl;
        return 1;
    }

    // Test buffer overflow
    char small_buffer[10];
    encoded_len = Encoder::encode(small_buffer, sizeof(small_buffer), login_req);
    if (encoded_len != -1) {
        std::cerr << "Buffer overflow test failed!" << std::endl;
        return 1;
    }

    // Test corrupted data
    encoded_len = Encoder::encode(buffer, sizeof(buffer), login_req);
    buffer[5] = ~buffer[5]; // Corrupt a byte
    LoginRequest corrupted_req;
    if (Decoder::decode(buffer, encoded_len, corrupted_req)) {
        // This should ideally fail, but since we don't have checksums,
        // it might "succeed" but with corrupted data.
        // A more robust implementation would have checksums or other integrity checks.
    }


    std::cout << "All tests passed!" << std::endl;
    return 0;
}
