#include "risk_system.hpp"
#include "strategy.hpp"
#include <iostream>
#include <cmath>
#include <cstdlib>

RiskSystem::RiskSystem(Strategy& strat, OrderEntryClient& oe, PositionTracker& pos, ExposureTracker& exposure, RiskLimits limits, PNLTracker& pnl)
    : strat_(strat)
    , oe_(oe)
    , pos_(pos)
    , exposure_(exposure)
    , limits_(limits)
    , pnl_(pnl)
    , second_window_start_(std::chrono::steady_clock::now())
{}

RiskSystem::~RiskSystem() {}

// ── Callback wiring ───────────────────────────────────────────────────────────

void RiskSystem::wire_callbacks(uint32_t symbol_id) {
    symbol_id_ = symbol_id;

    auto prev_fill = oe_.callbacks.on_fill;
    oe_.callbacks.on_fill = [this, prev_fill](const order_fill& f) {
        const TrackedOrder* order = oe_.getOrder(f.order_id);
        bool     relevant = order && order->symbol == symbol_id_;
        SIDE     side     = relevant ? order->side : SIDE::BUY;
        uint32_t qty      = f.quantity;
        int32_t  price    = f.price;

        if (prev_fill) prev_fill(f);  // OE client marks order FILLED/PARTIALLY_FILLED here

        if (relevant) {
            pos_.update_position(side, Quantity{qty});
            pnl_.on_fill(side, qty, price);
            // No exposure_.on_fill() needed — sum_outstanding() re-derives from order state
            check_shutdown_conditions();

            // If this fill pushed position to the limit, cancel every outstanding order
            // on the dangerous side before any of them can also fill and overshoot.
            int32_t new_pos = static_cast<int32_t>(pos_.getPosition().raw());
            SIDE dangerous = (new_pos >= static_cast<int32_t>(limits_.max_position)) ? SIDE::BUY
                           : (new_pos <= -static_cast<int32_t>(limits_.max_position)) ? SIDE::SELL
                           : static_cast<SIDE>(-1);
            if (static_cast<int>(dangerous) != -1) {
                std::vector<uint64_t> to_cancel;
                for (const auto& [oid, o] : oe_.orders()) {
                    if (o.symbol == symbol_id_ && o.side == dangerous &&
                        (o.state == OrderState::PENDING ||
                         o.state == OrderState::LIVE    ||
                         o.state == OrderState::PARTIALLY_FILLED))
                        to_cancel.push_back(oid);
                }
                for (uint64_t oid : to_cancel) {
                    std::cerr << "[RISK] Cancelling order=" << oid
                              << " (pos=" << new_pos << " at limit)\n";
                    oe_.sendDeleteOrder(oid);
                }
            }
        }
    };

    // ── Ack ──────────────────────────────────────────────────────────────────
    auto prev_ack = oe_.callbacks.on_ack;
    oe_.callbacks.on_ack = [prev_ack](const order_ack& a) {
        if (prev_ack) prev_ack(a);
        // OE client marks order LIVE here; exposure picks it up automatically
    };

    // ── Closed ───────────────────────────────────────────────────────────────
    auto prev_closed = oe_.callbacks.on_closed;
    oe_.callbacks.on_closed = [prev_closed](const order_closed& c) {
        if (prev_closed) prev_closed(c);
        // OE client marks order CANCELLED here; exposure picks it up automatically
    };

    // ── Reject ───────────────────────────────────────────────────────────────
    auto prev_reject = oe_.callbacks.on_reject;
    oe_.callbacks.on_reject = [prev_reject](const order_reject& r) {
        if (prev_reject) prev_reject(r);
        // OE client marks order REJECTED here; exposure picks it up automatically
    };
}

// ── Market data updates ───────────────────────────────────────────────────────

void RiskSystem::on_seq_update() {
    orders_this_seq_ = 0;
}

void RiskSystem::update_market(int32_t best_bid, int32_t best_ask) {
    best_bid_ = best_bid;
    best_ask_ = best_ask;
    pnl_.update_mark_price((best_bid + best_ask) / 2);
    check_shutdown_conditions();  // re-evaluate PnL every market data tick
}

// ── Order validation ──────────────────────────────────────────────────────────

bool RiskSystem::check_order(SIDE side, uint32_t qty, int32_t price) {
    // (6) Reject everything once an emergency shutdown has been triggered
    if (shutdown_triggered_) {
        std::cerr << "[RISK] REJECT: system is shut down\n";
        return false;
    }

    // (i) Connection sanity — no point validating if we can't send
    if (!oe_.isConnected()) {
        std::cerr << "[RISK] REJECT: not connected to exchange\n";
        return false;
    }

    // (i) Zero-qty order is always invalid
    if (qty == 0) {
        std::cerr << "[RISK] REJECT: zero quantity\n";
        return false;
    }

    // (a) Max qty per order
    if (qty > limits_.max_order_qty) {
        std::cerr << "[RISK] REJECT (a): qty=" << qty
                  << " exceeds max_order_qty=" << limits_.max_order_qty << "\n";
        return false;
    }

    // Flattening orders reduce position risk — skip exposure/qty-headroom checks (b), (c), (e)
    // for them so that piled-up unacked cancels can't block risk-reducing sells/buys.
    int32_t cur_pos = static_cast<int32_t>(pos_.getPosition().raw());
    bool flattening = (side == SIDE::SELL && cur_pos > 0) ||
                      (side == SIDE::BUY  && cur_pos < 0);

    // (b) Max outstanding qty per side
    if (!flattening) {
        if (side == SIDE::BUY) {
            uint64_t projected = (uint64_t)exposure_.get_outstanding_buy_qty() + qty;
            if (projected > limits_.max_qty_per_side) {
                std::cerr << "[RISK] REJECT (b): projected outstanding buy qty=" << projected
                          << " exceeds max_qty_per_side=" << limits_.max_qty_per_side << "\n";
                return false;
            }
        } else {
            uint64_t projected = (uint64_t)exposure_.get_outstanding_sell_qty() + qty;
            if (projected > limits_.max_qty_per_side) {
                std::cerr << "[RISK] REJECT (b): projected outstanding sell qty=" << projected
                          << " exceeds max_qty_per_side=" << limits_.max_qty_per_side << "\n";
                return false;
            }
        }
    }

    // (c) Max exposure per side
    if (!flattening) {
        if (side == SIDE::BUY) {
            int64_t projected = exposure_.get_buy_exposure() + (int64_t)qty;
            if (projected > limits_.max_exposure) {
                std::cerr << "[RISK] REJECT (c): projected buy exposure=" << projected
                          << " exceeds max_exposure=" << limits_.max_exposure << "\n";
                return false;
            }
        } else {
            int64_t projected = exposure_.get_sell_exposure() - (int64_t)qty;
            if (projected < -static_cast<int64_t>(limits_.max_exposure)) {
                std::cerr << "[RISK] REJECT (c): projected sell exposure=" << projected
                          << " below min_exposure=" << -static_cast<int64_t>(limits_.max_exposure) << "\n";
                return false;
            }
        }
    }

    // (d) Valid price — basic bounds
    if (price <= 0) {
        std::cerr << "[RISK] REJECT (d): price=" << price << " must be positive\n";
        return false;
    }
    if (price < limits_.min_price) {
        std::cerr << "[RISK] REJECT (d): price=" << price
                  << " below min_price=" << limits_.min_price << "\n";
        return false;
    }
    if (price > limits_.max_price) {
        std::cerr << "[RISK] REJECT (d): price=" << price
                  << " above max_price=" << limits_.max_price << "\n";
        return false;
    }
    // (d) Fat-finger: price must not be wildly outside current market
    if (best_bid_ > 0 && best_ask_ > 0 && limits_.max_price_bands > 0.0) {
        if (side == SIDE::BUY) {
            int32_t ceiling = static_cast<int32_t>(best_ask_ * (1.0 + limits_.max_price_bands));
            if (price > ceiling) {
                std::cerr << "[RISK] REJECT (d): buy price=" << price
                          << " more than " << (limits_.max_price_bands * 100) << "% above best_ask="
                          << best_ask_ << " (ceiling=" << ceiling << ")\n";
                return false;
            }
        } else {
            int32_t floor = static_cast<int32_t>(best_bid_ * (1.0 - limits_.max_price_bands));
            if (price < floor) {
                std::cerr << "[RISK] REJECT (d): sell price=" << price
                          << " more than " << (limits_.max_price_bands * 100) << "% below best_bid="
                          << best_bid_ << " (floor=" << floor << ")\n";
                return false;
            }
        }
    }

    // (e) Position at limit.
    //     Always include outstanding orders on the SAME SIDE as the new order: those
    //     orders will fill and push position further in that direction.
    //     For flattening SELL: outstanding_sell counts cancel-pending orders that bloat
    //     the sum — cap it so slow cancel-acks don't permanently block risk reduction.
    //     For flattening BUY: outstanding_buy must be counted in full because those buys
    //     can fill and drive position to the long limit (this is what caused the +11 overshoot).
    {
        auto [outstanding_buy, outstanding_sell] = exposure_.sum_outstanding();

        if (side == SIDE::BUY) {
            int32_t projected = cur_pos + static_cast<int32_t>(outstanding_buy)
                                        + static_cast<int32_t>(qty);
            if (projected > static_cast<int32_t>(limits_.max_position)) {
                std::cerr << "[RISK] REJECT (e): projected long=" << projected
                        << " exceeds max=" << limits_.max_position << "\n";
                return false;
            }
        } else {
            // For flattening sells, cap outstanding_sell at max_position so that
            // a pile-up of cancel-pending orders can't permanently block new sells.
            // Safety is preserved: if the capped qty all fill, position moves at most
            // max_position ticks toward short, bounded by the hard cap below.
            uint32_t out_sell_effective = flattening
                ? std::min(outstanding_sell, static_cast<uint32_t>(limits_.max_position))
                : outstanding_sell;
            int32_t projected = cur_pos - static_cast<int32_t>(out_sell_effective)
                                        - static_cast<int32_t>(qty);
            if (projected < -static_cast<int32_t>(limits_.max_position)) {
                std::cerr << "[RISK] REJECT (e): projected short=" << projected
                        << " exceeds max short=" << -static_cast<int32_t>(limits_.max_position) << "\n";
                return false;
            }
        }
    }

    // Absolute hard cap — no order may push |position| past shutdown_max_position,
    // regardless of any other logic.  Catches overshoot in both directions.
    {
        int32_t projected = (side == SIDE::BUY)
            ? cur_pos + static_cast<int32_t>(qty)
            : cur_pos - static_cast<int32_t>(qty);
        if (std::abs(projected) > static_cast<int32_t>(limits_.shutdown_max_position)) {
            std::cerr << "[RISK] REJECT (hard cap): projected pos=" << projected
                      << " exceeds shutdown_max=" << limits_.shutdown_max_position << "\n";
            return false;
        }
    }

    // (f) Orders per second rate limit
    {
        auto now = std::chrono::steady_clock::now();
        auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
            now - second_window_start_).count();
        if (elapsed >= 1) {
            second_window_start_ = now;
            orders_this_second_  = 0;
        }
        if (orders_this_second_ >= limits_.max_orders_per_second) {
            std::cerr << "[RISK] REJECT (f): " << orders_this_second_
                      << " orders already sent this second (max="
                      << limits_.max_orders_per_second << ")\n";
            return false;
        }
        orders_this_second_++;
    }

    // (g) Orders per market-data seq update
    if (orders_this_seq_ >= limits_.max_orders_per_seq) {
        std::cerr << "[RISK] REJECT (g): " << orders_this_seq_
                  << " orders already sent this seq update (max="
                  << limits_.max_orders_per_seq << ")\n";
        return false;
    }
    orders_this_seq_++;

    // (h) Max un-acked (PENDING) orders
    {
        uint32_t pending_count = 0;
        for (const auto& [id, order] : oe_.orders()) {
            if (order.state == OrderState::PENDING)
                pending_count++;
        }
        if (pending_count >= limits_.max_unacked_orders) {
            std::cerr << "[RISK] REJECT (h): " << pending_count
                      << " orders pending ACK (max=" << limits_.max_unacked_orders << ")\n";
            return false;
        }
    }

    return true;
}

// ── Headroom query ────────────────────────────────────────────────────────────

uint32_t RiskSystem::qty_headroom(SIDE side) const {
    int32_t pos     = static_cast<int32_t>(pos_.getPosition().raw());
    int64_t max_exp = static_cast<int64_t>(limits_.max_exposure);
    int32_t max_pos = limits_.max_position;

    // Flattening: bypass (b) and (c).
    // (e) is still enforced — see check_order for the per-direction logic.
    bool flattening = (side == SIDE::SELL && pos > 0) ||
                      (side == SIDE::BUY  && pos < 0);
    if (flattening) {
        auto [out_buy, out_sell] = exposure_.sum_outstanding();
        int64_t h = static_cast<int64_t>(limits_.max_order_qty);

        if (side == SIDE::BUY) {
            // BUY flattening: outstanding_buy counts in full (those fills push us long)
            int64_t e = static_cast<int64_t>(max_pos) - pos
                        - static_cast<int64_t>(out_buy);
            h = std::min(h, e);
        } else {
            // SELL flattening: cap outstanding_sell to avoid cancel-pending pile-up blocking us
            int64_t capped_out = std::min(static_cast<int64_t>(out_sell),
                                          static_cast<int64_t>(max_pos));
            int64_t e = static_cast<int64_t>(pos) - capped_out
                        + static_cast<int64_t>(max_pos);
            h = std::min(h, e);
        }
        // absolute hard cap distance
        int64_t hard = static_cast<int64_t>(limits_.shutdown_max_position)
                       - std::abs(static_cast<int64_t>(pos));
        h = std::min(h, hard);
        return h > 0 ? static_cast<uint32_t>(h) : 0;
    }

    int64_t h = static_cast<int64_t>(limits_.max_order_qty);  // ceiling from (a)

    if (side == SIDE::BUY) {
        // (c) how many more buys before exceeding long exposure limit
        int64_t c = max_exp - exposure_.get_buy_exposure();
        // (e) how many more buys before exceeding long position limit
        int32_t out_buy = static_cast<int32_t>(exposure_.get_outstanding_buy_qty());
        int64_t e = static_cast<int64_t>(max_pos) - pos - out_buy;
        // (b) how many more outstanding buy orders are allowed
        int64_t b = static_cast<int64_t>(limits_.max_qty_per_side)
                  - static_cast<int64_t>(exposure_.get_outstanding_buy_qty());
        h = std::min({h, c, e, b});
    } else {
        // (c) corrected: how far from the short exposure limit
        int64_t c = exposure_.get_sell_exposure() + max_exp;
        // (e) corrected: how far from the short position limit
        int32_t out_sell = static_cast<int32_t>(exposure_.get_outstanding_sell_qty());
        int64_t e = static_cast<int64_t>(pos) - out_sell + max_pos;
        // (b) how many more outstanding sell orders are allowed
        int64_t b = static_cast<int64_t>(limits_.max_qty_per_side)
                  - static_cast<int64_t>(exposure_.get_outstanding_sell_qty());
        h = std::min({h, c, e, b});
    }

    return h > 0 ? static_cast<uint32_t>(h) : 0;
}

// ── Modify validation ─────────────────────────────────────────────────────────

bool RiskSystem::check_modify(uint64_t order_id, SIDE side, uint32_t new_qty, int32_t new_price) {
    const TrackedOrder* order = oe_.getOrder(order_id);
    if (!order) {
        std::cerr << "[RISK] REJECT modify: order_id=" << order_id << " not found\n";
        return false;
    }
    // Cannot modify a terminal order
    if (order->state == OrderState::CANCELLED ||
        order->state == OrderState::FILLED    ||
        order->state == OrderState::REJECTED) {
        std::cerr << "[RISK] REJECT modify: order_id=" << order_id
                  << " is in terminal state\n";
        return false;
    }

    // Compute qty delta against the remaining (unfilled) quantity
    int64_t delta = static_cast<int64_t>(new_qty) - static_cast<int64_t>(order->remaining_qty);

    if (delta <= 0) {
        // Reducing or holding qty — exposure only improves; just check price + session
        // Use qty=0 so check_order skips qty/exposure/position checks
        return check_order(side, 0, new_price);
    }

    // Increasing qty — run full checks on the incremental delta
    return check_order(side, static_cast<uint32_t>(delta), new_price);
}

void RiskSystem::check_shutdown_conditions() {
    if (shutdown_triggered_) return;

    int64_t realized = pnl_.get_realized_pnl();
    int64_t total    = pnl_.get_total_pnl();
    int32_t pos      = static_cast<int32_t>(pos_.getPosition().raw());

    // Use total PnL if we have a valid mark, otherwise fall back to realized only
    int64_t pnl_to_check = (best_bid_ > 0 && best_ask_ > 0) ? total : realized;

    if (pnl_to_check < limits_.shutdown_min_pnl) {
        std::cerr << "[RISK] EMERGENCY SHUTDOWN: PNL=" << pnl_to_check
                  << " below minimum=" << limits_.shutdown_min_pnl << "\n";
        shutdown_triggered_ = true;
        shutdown();
        return;
    }

    if (std::abs(pos) > static_cast<int32_t>(limits_.shutdown_max_position)) {
        std::cerr << "[RISK] EMERGENCY SHUTDOWN: |position|=" << std::abs(pos)
                  << " exceeds max=" << limits_.shutdown_max_position << "\n";
        shutdown_triggered_ = true;
        shutdown();
    }
}

// ── Lifecycle ─────────────────────────────────────────────────────────────────

void RiskSystem::cancel_all_orders() {
    oe_.cancel_all_orders();
}

void RiskSystem::enter_closing_mode() {
    shutdown_triggered_ = true;
}

void RiskSystem::shutdown() {
    cancel_all_orders();
    strat_.shutdown();
    if (oe_.isConnected()) oe_.disconnect();  // guard added
}
