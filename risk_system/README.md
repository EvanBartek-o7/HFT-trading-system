# Risk System

Pre-send order validation and emergency shutdown for the HFT trading system.

---

## What was built

### Risk System (`risk_system/`)

- **`track_exposure.hpp/cpp`** — `ExposureTracker`: computes buy/sell exposure on-demand from the OEClient's live order map. No separate running totals — queries the order map directly for correctness.
- **`track_PNL.hpp/cpp`** — `PNLTracker`: tracks realized PNL via notional accounting (sell notional − buy notional) and unrealized PNL via mark-to-market (position × mark price).
- **`risk_system.hpp/cpp`** — `RiskSystem` with full pre-send order validation:
  - **(a)** max qty per order
  - **(b)** max total outstanding qty per side
  - **(c)** max exposure per side
  - **(d)** price bounds (hard floor/ceiling) + fat-finger band vs best bid/ask
  - **(e)** position limit — rejects orders that would increase |position| past the max
  - **(f)** orders-per-second rate limit
  - **(g)** orders-per-market-data-sequence-update limit
  - **(h)** max unacknowledged (PENDING) orders
  - **(6)** emergency shutdown: fires if total PNL drops below a floor or |position| exceeds a ceiling after any fill
- **`test_risk.cpp`** + **`Makefile`** — unit tests for all of the above; run with `make run` (no exchange) or `make run_live` (requires exchange connection)

### Order Entry (`orderEntry/`)

- Added `cancel_all_orders()` — iterates the internal orders map, sends a delete for every LIVE or PARTIALLY_FILLED order.
- Wrapped `oe_protocol.H` in `namespace oe {}` to resolve name collisions with `dgram.hpp` when both are included in the same translation unit.

### Shared Types (`classes/include/types.hpp`)

- Added canonical `enum class SIDE : uint8_t { BUY=1, SELL=2 }` — unified across all modules (previously duplicated in `dgram.hpp` and `oe_protocol.H`).

### Strategy (`strategy/`)

- `cancel_all_orders()` delegates to `oe_.cancel_all_orders()`.
- `shutdown()` cancels all open orders then signals strategy stopped.

---

## How to run the tests

```bash
cd risk_system/
make          # build
make run      # run unit tests (no exchange needed)
make run_live # run unit + integration tests (exchange must be reachable)
```

---

## What still needs to be connected to `main`

The risk system is fully implemented but not yet wired into the main application loop. The following steps are required:

| Gap | What to do |
|-----|------------|
| `RiskSystem` not instantiated in main | Construct it with a `RiskLimits` config; call `risk.wire_callbacks()` once at startup |
| `update_market()` not called | In the main loop, call `risk.update_market(best_bid, best_ask)` after each orderbook update — keeps fat-finger checks and mark-to-market in sync |
| `on_seq_update()` not called | Call `risk.on_seq_update()` at the start of each market data packet to reset the per-sequence order counter |
| Strategy does not gate on risk | Before calling `oe.sendNewOrder(...)`, check `risk.check_order(side, qty, price)` and only send if it returns `true` |
| Evaluation / signal generation | Not yet implemented — this sits between the orderbook update and strategy order creation |
| Shared `PositionTracker` instance | One `PositionTracker` must be constructed in main and passed by reference to both `Strategy` and `RiskSystem` so they share the same position state |

### Intended main loop flow

```
1. Receive market data packet
2. Update orderbook
3. risk.on_seq_update()               // reset per-seq counter
4. risk.update_market(bid, ask)       // update fat-finger anchors + mark price
5. [Evaluation / signal — TODO]       // decide whether to trade
6. strategy creates order internally
7. if (risk.check_order(side, qty, price))
8.     oe.sendNewOrder(...)
```

---

## Key design decisions

- **ExposureTracker queries on-demand** rather than maintaining separate running totals, so it is always consistent with OEClient's order state without any sync complexity.
- **`RiskLimits` has two position-related fields**: `max_position` (pre-send check — blocks orders that would grow position past the limit) and `shutdown_max_position` (post-fill hard stop — triggers full shutdown if position IS exceeded after a confirmed fill).
- **Emergency shutdown uses a `shutdown_triggered_` flag** rather than a C++ exception, since throwing from within a callback is problematic. Once triggered, all subsequent `check_order()` calls return `false` immediately.
- **`check_modify()` uses `remaining_qty`** (not original qty) when computing the size delta, so partial fills are handled correctly.
