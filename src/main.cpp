#include "book.hpp"
#include <algorithm>
#include <chrono>
#include <charconv>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>

using namespace marketreplay;

static bool integer(const std::string& token, I& out) {
    std::string_view value(token);
    if (value.starts_with('+')) {
        value.remove_prefix(1);
        if (value.empty() || value.front() == '-') return false;
    }
    auto result=std::from_chars(value.data(),value.data()+value.size(),out);
    return result.ec==std::errc{} && result.ptr==value.data()+value.size();
}
static bool parse(const std::string& line, Event& e) {
    std::istringstream in(line);
    std::vector<std::string> words;
    for(std::string word;in>>word;) words.push_back(word);
    if(words.size()<2 || words[0].size()!=1 || !integer(words[1],e.id)) return false;
    e.kind=words[0][0]; e.price=e.qty=0; e.buy=false;
    if(e.kind=='A') {
        if(words.size()!=5 || (words[2]!="B" && words[2]!="S")) return false;
        e.buy=words[2]=="B";
        return integer(words[3],e.price) && integer(words[4],e.qty);
    }
    if(e.kind=='R') return words.size()==4 && integer(words[2],e.price) && integer(words[3],e.qty);
    return e.kind=='C' && words.size()==2;
}
static void replay() {
    Book book;
    std::vector<Trade> trades;
    std::string line;
    while (std::getline(std::cin, line)) {
        Event e{};
        bool accepted = parse(line, e) && book.apply(e, trades);
        if (!accepted) trades.clear();
        book.check();
        std::cout << "{\"accepted\":" << (accepted ? "true" : "false") << ",\"trades\":[";
        for (std::size_t i = 0; i < trades.size(); ++i) {
            if (i) std::cout << ',';
            auto t = trades[i];
            std::cout << '[' << t.buy << ',' << t.sell << ',' << t.price << ',' << t.qty << ']';
        }
        std::cout << "],\"book\":[";
        auto state = book.snapshot();
        for (std::size_t i = 0; i < state.size(); ++i) {
            if (i) std::cout << ',';
            auto o = state[i];
            std::cout << '[' << o.id << ",\"" << (o.buy ? 'B' : 'S') << "\"," << o.price << ',' << o.qty << ']';
        }
        std::cout << "]}\n";
    }
}
static void bench() {
    // Deterministic SIMULATED order flow: FIFO adds, partial trades, replace and cancellation.
    std::vector<Event> events;
    for (I i = 0; i < 20000; ++i) {
        I a = 100000+3*i+1, b=a+1, s=a+2, p=100+(i%32);
        events.insert(events.end(), {{'A',a,true,p,10},{'A',b,true,p,10},
            {'R',a,false,p,10},{'A',s,false,p,15},{'C',a,false,0,0}});
    }
    constexpr int repeats = 20, warmups = 3;
    constexpr std::size_t batch = 1000;
    std::vector<double> ns_per_batch, rates;
    std::uint64_t checksum = 0;
    for (int repeat=-warmups; repeat<repeats; ++repeat) {
        Book book;
        std::vector<Trade> trades; trades.reserve(4);
        for (I level=1; level<=64; ++level) {
            for (I slot=0; slot<8; ++slot) {
                I id=(level-1)*8+slot+1;
                if (!book.apply({'A',id,true,level,100},trades) ||
                    !book.apply({'A',id+512,false,999+level,100},trades))
                    throw std::logic_error("background initialization failed");
            }
        }
        double elapsed = 0;
        for (std::size_t at=0; at<events.size(); at+=batch) {
            auto start=std::chrono::steady_clock::now();
            for (std::size_t j=at; j<at+batch; ++j) {
                if (!book.apply(events[j],trades)) throw std::logic_error("benchmark rejected event");
                for (auto t:trades) checksum += static_cast<std::uint64_t>(t.price*t.qty);
            }
            auto stop=std::chrono::steady_clock::now();
            double ns=std::chrono::duration<double,std::nano>(stop-start).count();
            if (repeat>=0) ns_per_batch.push_back(ns);
            elapsed += ns;
        }
        book.check();
        if (book.snapshot().size()!=1024) throw std::logic_error("background book changed");
        if (repeat>=0) rates.push_back(events.size()*1e9/elapsed);
    }
    std::sort(ns_per_batch.begin(),ns_per_batch.end()); std::sort(rates.begin(),rates.end());
    auto q=[&](double fraction){return ns_per_batch.at(static_cast<std::size_t>(std::ceil(fraction*ns_per_batch.size()))-1);};
    std::cout << std::fixed << std::setprecision(3)
        << "{\"simulated\":true,\"events_per_replay\":" << events.size()
        << ",\"warmup_replays\":" << warmups << ",\"measured_replays\":" << repeats
        << ",\"background_resting_orders\":1024,\"background_price_levels\":128"
        << ",\"batch_events\":" << batch << ",\"timed_batches\":" << ns_per_batch.size()
        << ",\"median_events_per_second\":" << (rates[9]+rates[10])/2
        << ",\"p50_batch_microseconds\":" << q(.50)/1000
        << ",\"p99_batch_microseconds\":" << q(.99)/1000
        << ",\"checksum\":" << checksum << ",\"replay_rates_sorted\":[";
    for (std::size_t i=0;i<rates.size();++i) {if(i) std::cout << ',';std::cout << rates[i];}
    std::cout << "],\"batch_nanoseconds_sorted\":[";
    for (std::size_t i=0;i<ns_per_batch.size();++i) {if(i) std::cout << ',';std::cout << ns_per_batch[i];}
    std::cout << "]}\n";
}
int main(int argc,char** argv) {
    try {
        if (argc==2 && std::string(argv[1])=="--benchmark") bench();
        else if (argc==1) replay();
        else { std::cerr << "usage: marketreplay [--benchmark]\n"; return 2; }
    } catch(const std::exception& e) {std::cerr << e.what() << '\n';return 1;}
}
