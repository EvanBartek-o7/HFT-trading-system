#pragma once
#ifndef TYPES_HPP
#define TYPES_HPP

#include <cstdint>
#include <functional>
#include <iostream>

template<typename T, typename Tag>
struct StrongType {
    T value;
    
    StrongType() : value{} {}
    explicit StrongType(T v) : value(v) {}
    
    // Explicit conversion back to underlying type
    explicit operator T() const { return value; }
    T raw() const { return value; }
    
    // Comparison operators
    bool operator==(const StrongType& other) const { return value == other.value; }
    bool operator!=(const StrongType& other) const { return value != other.value; }
    bool operator<(const StrongType& other) const { return value < other.value; }
    bool operator>(const StrongType& other) const { return value > other.value; }
    bool operator<=(const StrongType& other) const { return value <= other.value; }
    bool operator>=(const StrongType& other) const { return value >= other.value; }
    
    // Arithmetic within same type
    StrongType operator+(const StrongType& other) const { return StrongType(value + other.value); }
    StrongType operator-(const StrongType& other) const { return StrongType(value - other.value); }
    StrongType& operator+=(const StrongType& other) { value += other.value; return *this; }
    StrongType& operator-=(const StrongType& other) { value -= other.value; return *this; }
    
    // constexpr for magic num


    //stream output
    friend std::ostream& operator<<(std::ostream& os, const StrongType& obj) {
        os << obj.value;
        return os;
    }
};

// Tags
struct PriceTag {};
struct QuantityTag {};
struct OrderIdTag {};
struct SymbolTag {};
struct SeqNumTag {};
struct MagicNumTag {};
struct CountTag {};

// Strong types
using Price = StrongType<int32_t, PriceTag>;
using Quantity = StrongType<uint32_t, QuantityTag>;
using OrderId = StrongType<uint64_t, OrderIdTag>;
using Symbol = StrongType<uint32_t, SymbolTag>;
using SeqNum = StrongType<uint32_t, struct SeqNumTag>;
using Count = StrongType<size_t, struct CountTag>;

enum class SIDE : uint8_t {
    BUY  = 1,
    SELL = 2,
};

// Hash support for use in unordered_map
namespace std {
    template<typename T, typename Tag>
    struct hash<StrongType<T, Tag>> {
        size_t operator()(const StrongType<T, Tag>& st) const {
            return hash<T>{}(st.value);
        }
    };
}

#endif // TYPES_HPP