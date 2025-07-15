#pragma once
#include "Msgs.h"
#include <cstring>

class Encoder {
public:
    template<typename T>
    static bool encode(char* buffer, int& offset, const T& value, int buffer_size) {
        if (offset + sizeof(T) > buffer_size) {
            return false;
        }
        memcpy(buffer + offset, &value, sizeof(T));
        offset += sizeof(T);
        return true;
    }


    static int encode(char* buffer, int buffer_size, const LoginRequest& msg) {
        int offset = 0;


        if (!encode(buffer, offset, msg.MessageType, buffer_size)) return -1;



        if (!encode(buffer, offset, msg.Username, buffer_size)) return -1;



        if (!encode(buffer, offset, msg.Password, buffer_size)) return -1;


        return offset;
    }

    static int encode(char* buffer, int buffer_size, const NewOrder& msg) {
        int offset = 0;


        if (!encode(buffer, offset, msg.MessageType, buffer_size)) return -1;



        if (!encode(buffer, offset, msg.ClOrdID, buffer_size)) return -1;



        uint8_t bitfield = 0;

        if (msg.OptionalFields.has_Price) {
            bitfield |= (1 << 0);
        }

        if (msg.OptionalFields.has_ExpireTime) {
            bitfield |= (1 << 1);
        }

        if (!encode(buffer, offset, bitfield, buffer_size)) return -1;

        if (msg.OptionalFields.has_Price) {
            if (!encode(buffer, offset, msg.OptionalFields.Price, buffer_size)) return -1;
        }

        if (msg.OptionalFields.has_ExpireTime) {
            if (!encode(buffer, offset, msg.OptionalFields.ExpireTime, buffer_size)) return -1;
        }




        if (!encode(buffer, offset, (uint8_t)msg.Instruments_rows.size(), buffer_size)) return -1;
        for (const auto& row : msg.Instruments_rows) {

            if (!encode(buffer, offset, row.Side, buffer_size)) return -1;

            if (!encode(buffer, offset, row.Symbol, buffer_size)) return -1;

            if (!encode(buffer, offset, row.OrderQty, buffer_size)) return -1;

        }


        return offset;
    }

    static int encode(char* buffer, int buffer_size, const Logout& msg) {
        int offset = 0;


        if (!encode(buffer, offset, msg.MessageType, buffer_size)) return -1;



        if (!encode(buffer, offset, msg.Reason, buffer_size)) return -1;


        return offset;
    }

};