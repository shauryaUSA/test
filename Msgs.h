#pragma once
#include <cstdint>
#include <vector>
#include <string>


enum class MessageType : uint8_t {

    LoginRequest = 76,

    NewOrder = 38,

    Logout = 88,

};






class LoginRequest {
public:



    uint8_t MessageType;





    char Username[10];





    char Password[10];



};




class NewOrder {
public:



    uint8_t MessageType;





    char ClOrdID[20];




    class OptionalFields {
    public:

        bool has_Price = false;
        uint64_t Price;

        bool has_ExpireTime = false;
        uint32_t ExpireTime;

    } OptionalFields;



    class Instruments {
    public:


        char Side;



        char Symbol[8];



        uint32_t OrderQty;


    };
    std::vector<Instruments> Instruments_rows;


};




class Logout {
public:



    uint8_t MessageType;





    char Reason[10];



};
