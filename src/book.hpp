#pragma once
#include <cstdint>
#include <algorithm>
#include <iterator>
#include <list>
#include <map>
#include <stdexcept>
#include <unordered_map>
#include <vector>

namespace marketreplay {
using I = std::int64_t;
struct Order { I id, price, qty; bool buy; };
struct Trade { I buy, sell, price, qty; };
struct Event { char kind; I id; bool buy; I price, qty; };

// Integer ticks and shares only. No floating point enters matching decisions.
class Book {
    using Queue = std::list<Order>;
    using Levels = std::map<I, Queue>;
    struct Location { bool buy; I price; Queue::iterator order; };
    Levels bids_, asks_;
    std::unordered_map<I, Location> index_;
    static bool valid(I id, I price, I qty) {
        return id > 0 && price > 0 && price <= 1000000000 && qty > 0 && qty <= 1000000000;
    }
    void erase(I id) {
        auto at = index_.at(id);
        auto& levels = at.buy ? bids_ : asks_;
        auto level = levels.find(at.price);
        level->second.erase(at.order);
        if (level->second.empty()) levels.erase(level);
        index_.erase(id);
    }
    void insert(Order incoming, std::vector<Trade>& trades) {
        auto& opposite = incoming.buy ? asks_ : bids_;
        while (incoming.qty && !opposite.empty()) {
            auto level = incoming.buy ? opposite.begin() : std::prev(opposite.end());
            if ((incoming.buy && level->first > incoming.price) ||
                (!incoming.buy && level->first < incoming.price)) break;
            auto& resting = level->second.front();
            I quantity = std::min(incoming.qty, resting.qty);
            trades.push_back({incoming.buy ? incoming.id : resting.id,
                              incoming.buy ? resting.id : incoming.id,
                              resting.price, quantity});
            incoming.qty -= quantity;
            resting.qty -= quantity;
            if (!resting.qty) {
                index_.erase(resting.id);
                level->second.pop_front();
                if (level->second.empty()) opposite.erase(level);
            }
        }
        if (incoming.qty) {
            auto& queue = (incoming.buy ? bids_ : asks_)[incoming.price];
            queue.push_back(incoming);
            index_.emplace(incoming.id, Location{incoming.buy, incoming.price, std::prev(queue.end())});
        }
    }
public:
    Book() = default;
    Book(const Book&) = delete;
    Book& operator=(const Book&) = delete;
    // Active IDs are unique; an ID may be reused after it has fully left the book.
    // Replace keeps ID/side, loses all time priority, and may immediately trade.
    bool apply(const Event& e, std::vector<Trade>& trades) {
        trades.clear();
        if (e.kind == 'A') {
            if (!valid(e.id, e.price, e.qty) || index_.contains(e.id)) return false;
            insert({e.id, e.price, e.qty, e.buy}, trades);
        } else if (e.kind == 'C') {
            if (!index_.contains(e.id)) return false;
            erase(e.id);
        } else if (e.kind == 'R') {
            if (!valid(e.id, e.price, e.qty) || !index_.contains(e.id)) return false;
            bool side = index_.at(e.id).buy;
            erase(e.id);
            insert({e.id, e.price, e.qty, side}, trades);
        } else return false;
        return true;
    }
    std::vector<Order> snapshot() const {
        std::vector<Order> result;
        for (auto l = bids_.rbegin(); l != bids_.rend(); ++l)
            result.insert(result.end(), l->second.begin(), l->second.end());
        for (const auto& [price, queue] : asks_)
            result.insert(result.end(), queue.begin(), queue.end());
        return result;
    }
    void check() const {
        std::size_t count = 0;
        for (bool buy : {true, false}) {
            const auto& levels = buy ? bids_ : asks_;
            for (const auto& [price, queue] : levels) {
                if (queue.empty()) throw std::logic_error("empty level");
                for (auto it = queue.begin(); it != queue.end(); ++it) {
                    auto found = index_.find(it->id);
                    if (!valid(it->id, it->price, it->qty) || it->price != price || it->buy != buy ||
                        found == index_.end() || found->second.buy != buy || found->second.price != price ||
                        found->second.order != it) throw std::logic_error("index/book mismatch");
                    ++count;
                }
            }
        }
        if (count != index_.size()) throw std::logic_error("index size mismatch");
        if (!bids_.empty() && !asks_.empty() && bids_.rbegin()->first >= asks_.begin()->first)
            throw std::logic_error("crossed resting book");
    }
};
}
