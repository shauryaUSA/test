#pragma once
#include "Msgs.h"
#include <cstring>

class Decoder {
public:
    template<typename T>
    static bool decode(const char* buffer, int& offset, T& value, int buffer_size) {
        if (offset + sizeof(T) > buffer_size) {
            return false;
        }
        memcpy(&value, buffer + offset, sizeof(T));
        offset += sizeof(T);
        return true;
    }


    static bool decode(const char* buffer, int buffer_size, LoginRequest& msg) {
        int offset = 0;


        if (!decode(buffer, offset, msg.MessageType, buffer_size)) return false;



        if (!decode(buffer, offset, msg.Username, buffer_size)) return false;



        if (!decode(buffer, offset, msg.Password, buffer_size)) return false;


        return true;
    }

    static bool decode(const char* buffer, int buffer_size, NewOrder& msg) {
        int offset = 0;


        if (!decode(buffer, offset, msg.MessageType, buffer_size)) return false;



        if (!decode(buffer, offset, msg.ClOrdID, buffer_size)) return false;



        uint8_t bitfield;
        if (!decode(buffer, offset, bitfield, buffer_size)) return false;

        if (bitfield & (1 << 0)) {
            msg.OptionalFields.has_Price = true;
            if (!decode(buffer, offset, msg.OptionalFields.Price, buffer_size)) return false;
        }

        if (bitfield & (1 << 1)) {
            msg.OptionalFields.has_ExpireTime = true;
            if (!decode(buffer, offset, msg.OptionalFields.ExpireTime, buffer_size)) return false;
        }




        uint8_t num_Instruments;
        if (!decode(buffer, offset, num_Instruments, buffer_size)) return false;
        msg.Instruments_rows.resize(num_Instruments);
        for (int i = 0; i < num_Instruments; ++i) {

            if (!decode(buffer, offset, msg.Instruments_rows[i].Side, buffer_size)) return false;

            if (!decode(buffer, offset, msg.Instruments_rows[i].Symbol, buffer_size)) return false;

            if (!decode(buffer, offset, msg.Instruments_rows[i].OrderQty, buffer_size)) return false;

        }


        return true;
    }

    static bool decode(const char* buffer, int buffer_size, Logout& msg) {
        int offset = 0;


        if (!decode(buffer, offset, msg.MessageType, buffer_size)) return false;



        if (!decode(buffer, offset, msg.Reason, buffer_size)) return false;


        return true;
    }

};