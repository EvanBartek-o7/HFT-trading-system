#!/usr/bin/env python3
"""
NDFEX Market Data Order Book
Python implementation with epoll, real-time display, and CSV logging
"""

import socket
import struct
import select
import sys
import csv
import os
from collections import defaultdict
from typing import Dict, List, Tuple, Optional
from datetime import datetime
import signal

# Message type constants
MSG_TYPE_HEARTBEAT = 0
MSG_TYPE_NEW_ORDER = 1
MSG_TYPE_DELETE_ORDER = 2
MSG_TYPE_MODIFY_ORDER = 3
MSG_TYPE_TRADE = 4
MSG_TYPE_TRADE_SUMMARY = 5
MSG_TYPE_SNAPSHOT_INFO = 6

# Side constants
SIDE_BUY = 1
SIDE_SELL = 2

# Magic numbers
MAGIC_NUMBER = struct.unpack('<Q', b'GOIRISH!')[0]
SNAPSHOT_MAGIC_NUMBER = struct.unpack('<Q', b'SNAPSHOT')[0]

# Global flag for graceful shutdown
running = True


def signal_handler(sig, frame):
    global running
    print("\n\nShutdown signal received. Stopping...")
    running = False


signal.signal(signal.SIGINT, signal_handler)
signal.signal(signal.SIGTERM, signal_handler)


class PriceLevel:
    """Represents a single price level in the order book"""
    
    def __init__(self, price: int):
        self.price = price
        self.total_quantity = 0
        self.order_count = 0
        self.orders: Dict[int, int] = {}  # order_id -> quantity
    
    def add_order(self, order_id: int, quantity: int):
        self.orders[order_id] = quantity
        self.total_quantity += quantity
        self.order_count += 1
    
    def remove_order(self, order_id: int):
        if order_id in self.orders:
            self.total_quantity -= self.orders[order_id]
            del self.orders[order_id]
            self.order_count -= 1
    
    def modify_order(self, order_id: int, new_quantity: int):
        if order_id in self.orders:
            self.total_quantity = self.total_quantity - self.orders[order_id] + new_quantity
            self.orders[order_id] = new_quantity


class OrderBook:
    """Order book for a single symbol"""
    
    def __init__(self, symbol: int):
        self.symbol = symbol
        self.bids: Dict[int, PriceLevel] = {}  # price -> PriceLevel (sorted descending)
        self.asks: Dict[int, PriceLevel] = {}  # price -> PriceLevel (sorted ascending)
        self.order_locations: Dict[int, Tuple[int, int]] = {}  # order_id -> (side, price)
    
    def add_order(self, order_id: int, side: int, quantity: int, price: int):
        if quantity <= 0:
            raise ValueError(f"Invalid quantity: {quantity}")
        
        self.order_locations[order_id] = (side, price)
        
        if side == SIDE_BUY:
            if price not in self.bids:
                self.bids[price] = PriceLevel(price)
            self.bids[price].add_order(order_id, quantity)
        else:
            if price not in self.asks:
                self.asks[price] = PriceLevel(price)
            self.asks[price].add_order(order_id, quantity)
    
    def delete_order(self, order_id: int):
        if order_id not in self.order_locations:
            return
        
        side, price = self.order_locations[order_id]
        
        if side == SIDE_BUY:
            if price in self.bids:
                self.bids[price].remove_order(order_id)
                if self.bids[price].order_count == 0:
                    del self.bids[price]
        else:
            if price in self.asks:
                self.asks[price].remove_order(order_id)
                if self.asks[price].order_count == 0:
                    del self.asks[price]
        
        del self.order_locations[order_id]
    
    def modify_order(self, order_id: int, side: int, quantity: int, price: int):
        if quantity <= 0:
            raise ValueError(f"Invalid quantity: {quantity}")
        
        # Check if order exists at different price
        if order_id in self.order_locations:
            old_side, old_price = self.order_locations[order_id]
            if old_price != price:
                # Price changed - delete and re-add
                self.delete_order(order_id)
                self.add_order(order_id, side, quantity, price)
                return
        
        # Same price - just modify quantity
        self.order_locations[order_id] = (side, price)
        
        if side == SIDE_BUY:
            if price not in self.bids:
                self.bids[price] = PriceLevel(price)
            self.bids[price].modify_order(order_id, quantity)
        else:
            if price not in self.asks:
                self.asks[price] = PriceLevel(price)
            self.asks[price].modify_order(order_id, quantity)
    
    def get_best_bid_ask(self) -> Tuple[int, int, int, int]:
        """Returns (bid_qty, bid_price, ask_qty, ask_price)"""
        if self.bids:
            best_bid_price = max(self.bids.keys())
            best_bid_qty = self.bids[best_bid_price].total_quantity
        else:
            best_bid_price = 0
            best_bid_qty = 0
        
        if self.asks:
            best_ask_price = min(self.asks.keys())
            best_ask_qty = self.asks[best_ask_price].total_quantity
        else:
            best_ask_price = 0
            best_ask_qty = 0
        
        return best_bid_qty, best_bid_price, best_ask_qty, best_ask_price
    
    def clear(self):
        self.bids.clear()
        self.asks.clear()
        self.order_locations.clear()
    
    def get_total_orders(self) -> int:
        return sum(level.order_count for level in self.bids.values()) + \
               sum(level.order_count for level in self.asks.values())
    
    def get_price_levels(self) -> int:
        return len(self.bids) + len(self.asks)


class MarketDataHandler:
    """Handles market data messages and maintains order books"""
    
    def __init__(self, snapshots_file: str, trades_file: str):
        self.books: Dict[int, OrderBook] = {}
        self.last_live_seq_num = 0
        self.last_replay_seq_num = 0
        self.caught_up = False
        self.caught_up_printed = False  # Flag to print "Caught up!" only once
        self.snapshot_targets: Dict[int, Tuple[int, int]] = {}  # symbol -> (bid_count, ask_count)
        
        # Statistics
        self.packet_count = 0
        self.message_count = 0
        
        # CSV writers
        self.snapshots_file = open(snapshots_file, 'w', newline='')
        self.trades_file = open(trades_file, 'w', newline='')
        
        self.snapshots_writer = csv.writer(self.snapshots_file)
        self.snapshots_writer.writerow(['Symbol', 'SeqNum', 'BidQty', 'BidPrice', 'AskQty', 'AskPrice'])
        
        self.trades_writer = csv.writer(self.trades_file)
        self.trades_writer.writerow(['SeqNum', 'OrderID', 'Symbol', 'AggressorSide', 'TradeQty', 'TradePrice', 'Timestamp'])
    
    def close(self):
        self.snapshots_file.close()
        self.trades_file.close()
    
    def symbol_to_string(self, symbol: int) -> str:
        """Convert 4-byte symbol integer to string"""
        chars = []
        for i in range(4):
            c = (symbol >> (i * 8)) & 0xFF
            if c != 0:
                chars.append(chr(c))
        return ''.join(chars)
    
    def process_packet(self, buffer: bytes, is_replay: bool):
        """Process a complete packet (may contain multiple messages)"""
        self.packet_count += 1
        offset = 0
        length = len(buffer)
        
        while offset < length:
            # Check if we have enough data for a header
            if length - offset < 23:  # md_header size
                break
            
            # Parse header
            header = struct.unpack_from('<QHIQB', buffer, offset)
            magic_number, msg_length, seq_num, timestamp, msg_type = header
            
            # Validate magic number
            if magic_number not in (MAGIC_NUMBER, SNAPSHOT_MAGIC_NUMBER):
                print(f"Invalid magic number: {magic_number:016x}")
                break
            
            # Check if we have the complete message
            if offset + msg_length > length:
                print(f"Warning: Incomplete message at end of packet")
                break
            
            # Update sequence numbers
            if is_replay:
                self.last_replay_seq_num = seq_num
            else:
                self.last_live_seq_num = seq_num
            
            # Process message
            self.process_message(buffer, offset, msg_type, seq_num, timestamp, is_replay)
            self.message_count += 1
            
            # Move to next message
            offset += msg_length
    
    def process_message(self, buffer: bytes, offset: int, msg_type: int, 
                       seq_num: int, timestamp: int, is_replay: bool):
        """Process a single message"""
        
        if msg_type == MSG_TYPE_HEARTBEAT:
            pass
        
        elif msg_type == MSG_TYPE_NEW_ORDER:
            # Parse: header(23) + order_id(8) + symbol(4) + side(1) + quantity(4) + price(4) + flags(1)
            data = struct.unpack_from('<QIBII', buffer, offset + 23)
            order_id, symbol, side, quantity, price = data
            price = struct.unpack('<i', struct.pack('<I', price))[0]  # Convert to signed
            
            if symbol not in self.books:
                self.books[symbol] = OrderBook(symbol)
            
            self.books[symbol].add_order(order_id, side, quantity, price)
        
        elif msg_type == MSG_TYPE_DELETE_ORDER:
            # Parse: header(23) + order_id(8)
            order_id = struct.unpack_from('<Q', buffer, offset + 23)[0]
            
            for book in self.books.values():
                book.delete_order(order_id)
        
        elif msg_type == MSG_TYPE_MODIFY_ORDER:
            # Parse: header(23) + order_id(8) + side(1) + quantity(4) + price(4)
            data = struct.unpack_from('<QBII', buffer, offset + 23)
            order_id, side, quantity, price = data
            price = struct.unpack('<i', struct.pack('<I', price))[0]  # Convert to signed
            
            for book in self.books.values():
                book.modify_order(order_id, side, quantity, price)
        
        elif msg_type == MSG_TYPE_TRADE:
            
            # Parse: header(23) + order_id(8) + quantity(4) + price(4)
            data = struct.unpack_from('<QII', buffer, offset + 23)
            order_id, quantity, price = data
            price = struct.unpack('<i', struct.pack('<I', price))[0]  # Convert to signed
            
            # FIX: Remove the traded quantity from the order book
            found = False
            for book in self.books.values():
                if order_id in book.order_locations:
                    # This is the resting order that got traded against
                    side, _ = book.order_locations[order_id]
                    
                    # Check if we need to partially fill or fully fill
                    if side == SIDE_BUY:
                        # Find the price level
                        price_levels = book.bids
                    else:
                        price_levels = book.asks
                    
                    # Get the price for this order
                    order_price = book.order_locations[order_id][1]
                    
                    if order_price in price_levels:
                        level = price_levels[order_price]
                        
                        # Reduce the quantity
                        if order_id in level.orders:
                            current_qty = level.orders[order_id]
                            new_qty = current_qty - quantity
                            
                            if new_qty <= 0:
                                # Fully filled - remove the order
                                book.delete_order(order_id)
                            else:
                                # Partially filled - update quantity
                                level.modify_order(order_id, new_qty)
                            
                            found = True
                            break
            # Don't log individual TRADE messages - they're aggregated in TRADE_SUMMARY
            # This prevents double-counting
        
        elif msg_type == MSG_TYPE_TRADE_SUMMARY:
            # Parse: header(23) + symbol(4) + aggressor_side(1) + total_quantity(4) + last_price(4)
            data = struct.unpack_from('<IBII', buffer, offset + 23)
            symbol, aggressor_side, total_quantity, last_price = data
            last_price = struct.unpack('<i', struct.pack('<I', last_price))[0]  # Convert to signed
            
            # Log trade summary ONLY (this aggregates all TRADE messages)
            # This prevents double-counting with individual TRADE messages
            self.trades_writer.writerow([seq_num, 0, symbol, aggressor_side, total_quantity, last_price, timestamp])
        
        elif msg_type == MSG_TYPE_SNAPSHOT_INFO:
            # Parse: header(23) + symbol(4) + bid_count(4) + ask_count(4) + last_md_seq_num(4)
            data = struct.unpack_from('<IIII', buffer, offset + 23)
            symbol, bid_count, ask_count, last_md_seq_num = data
            
            # Clear book for this symbol
            if symbol not in self.books:
                self.books[symbol] = OrderBook(symbol)
            else:
                self.books[symbol].clear()
            
            self.snapshot_targets[symbol] = (bid_count, ask_count)
            
            # Check if caught up (only print message once)
            if last_md_seq_num <= self.last_live_seq_num:
                if not self.caught_up:
                    self.caught_up = True
                    if not self.caught_up_printed:
                        self.caught_up_printed = True
                        print(f"\n✓ Caught up! Replay seq: {last_md_seq_num}, Live seq: {self.last_live_seq_num}")
                        print("Now processing live market data...\n")
                else:
                    self.caught_up = True
        
        # Log BBO for snapshots (only on live feed after catching up)
        if not is_replay and self.caught_up:
            for symbol, book in self.books.items():
                bid_qty, bid_price, ask_qty, ask_price = book.get_best_bid_ask()
                self.snapshots_writer.writerow([symbol, seq_num, bid_qty, bid_price, ask_qty, ask_price])


def create_multicast_socket(mcast_addr: str, mcast_port: int, local_ip: str) -> socket.socket:
    """Create and configure a multicast socket"""
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM, socket.IPPROTO_UDP)
    
    # Set non-blocking
    sock.setblocking(False)
    
    # Allow reuse
    sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEPORT, 1)
    
    # Bind to multicast address
    sock.bind((mcast_addr, mcast_port))
    
    # Join multicast group
    mreq = struct.pack('4s4s', socket.inet_aton(mcast_addr), socket.inet_aton(local_ip))
    sock.setsockopt(socket.IPPROTO_IP, socket.IP_ADD_MEMBERSHIP, mreq)
    
    print(f"Subscribed to {mcast_addr}:{mcast_port} on interface {local_ip}")
    return sock


def display_order_book(book: OrderBook, symbol: int):
    """Display order book in formatted output"""
    print(f"\n{'='*50}")
    print(f">>> SYMBOL: {symbol} <<<")
    print("=== ORDER BOOK ===")
    print("      ASKS")
    print("  Price    | Qty    | Orders")
    print("  ---------+--------+-------")
    
    # Display asks (ascending order - top 10)
    ask_prices = sorted(book.asks.keys())[:10]
    for price in reversed(ask_prices):
        level = book.asks[price]
        print(f"  {price:8d} | {level.total_quantity:6d} | {level.order_count}")
    
    print("  ========= SPREAD =========")
    
    # Display bids (descending order - top 20)
    bid_prices = sorted(book.bids.keys(), reverse=True)[:20]
    for price in bid_prices:
        level = book.bids[price]
        print(f"  {price:8d} | {level.total_quantity:6d} | {level.order_count}")
    
    print("  ---------+--------+-------")
    print("      BIDS")
    print(f"Total Orders: {book.get_total_orders()} | Price Levels: {book.get_price_levels()}")
    print("===================")


def main():
    if len(sys.argv) < 6:
        print(f"Usage: {sys.argv[0]} <live_addr> <live_port> <replay_addr> <replay_port> <local_ip>")
        print(f"Example: {sys.argv[0]} 239.0.0.1 12345 239.0.0.2 12345 192.168.13.13")
        return 1
    
    live_addr = sys.argv[1]
    live_port = int(sys.argv[2])
    replay_addr = sys.argv[3]
    replay_port = int(sys.argv[4])
    local_ip = sys.argv[5]
    
    # Create output directory
    os.makedirs('data', exist_ok=True)
    
    # Clear existing CSV files on startup
    snapshots_path = 'data/snapshots.csv'
    trades_path = 'data/trades.csv'
    
    if os.path.exists(snapshots_path):
        os.remove(snapshots_path)
        print(f"Cleared existing {snapshots_path}")
    
    if os.path.exists(trades_path):
        os.remove(trades_path)
        print(f"Cleared existing {trades_path}")
    
    # Create handler
    handler = MarketDataHandler(snapshots_path, trades_path)
    
    try:
        # Create sockets
        replay_sock = create_multicast_socket(replay_addr, replay_port, local_ip)
        live_sock = create_multicast_socket(live_addr, live_port, local_ip)
        
        # Create epoll object
        epoll = select.epoll()
        epoll.register(replay_sock.fileno(), select.EPOLLIN)
        epoll.register(live_sock.fileno(), select.EPOLLIN)
        
        print("\nListening for market data...")
        print("Press Ctrl+C to stop\n")
        
        buffer_size = 65536
        display_counter = 0
        
        while running:
            # Wait for events (100ms timeout)
            events = epoll.poll(0.1)
            
            for fd, event in events:
                if event & select.EPOLLIN:
                    if fd == replay_sock.fileno():
                        try:
                            data, _ = replay_sock.recvfrom(buffer_size)
                            handler.process_packet(data, is_replay=True)
                        except BlockingIOError:
                            pass
                    
                    elif fd == live_sock.fileno():
                        try:
                            data, _ = live_sock.recvfrom(buffer_size)
                            handler.process_packet(data, is_replay=False)
                        except BlockingIOError:
                            pass
            
            # Display order book periodically (every 1000 packets after catching up)
            if handler.caught_up:
                display_counter += 1
                if display_counter >= 10:
                    display_counter = 0
                    # Display first symbol's book
                    if handler.books:
                        first_symbol = next(iter(handler.books.keys()))
                        display_order_book(handler.books[first_symbol], first_symbol)
                        print(f"Packets: {handler.packet_count}, Messages: {handler.message_count}, Last seq: {handler.last_live_seq_num}")
        
        print(f"\nStopped. Packets: {handler.packet_count}, Messages: {handler.message_count}, Last seq: {handler.last_live_seq_num}")
        
    finally:
        # Cleanup
        handler.close()
        epoll.close()
        replay_sock.close()
        live_sock.close()
    
    return 0


if __name__ == '__main__':
    sys.exit(main())