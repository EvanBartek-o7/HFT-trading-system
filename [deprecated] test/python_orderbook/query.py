#!/usr/bin/env python3
"""
NDFEX Query Tool
Queries BBO and trade volume from CSV files
"""

import sys
import csv
from typing import Optional, Tuple


def query_bbo(symbol: int, seq_num: int) -> Optional[Tuple[int, int, int, int]]:
    """
    Query best bid/offer at or before a sequence number
    Returns: (bid_qty, bid_price, ask_qty, ask_price) or None
    """
    snapshots_file = 'data/snapshots.csv'
    
    try:
        with open(snapshots_file, 'r') as f:
            reader = csv.DictReader(f)
            
            best_seq = 0
            best_result = None
            first_valid_seq = None
            last_valid_seq = 0
            symbol_exists = False
            
            for row in reader:
                row_symbol = int(row['Symbol'])
                row_seq = int(row['SeqNum'])
                
                if row_symbol != symbol:
                    continue
                
                symbol_exists = True
                
                # Track first and last sequence for this symbol
                if row_seq != 0:
                    if first_valid_seq is None or row_seq < first_valid_seq:
                        first_valid_seq = row_seq
                    if row_seq > last_valid_seq:
                        last_valid_seq = row_seq
                
                # Skip if beyond target
                if row_seq > seq_num:
                    continue
                
                # Keep closest to target
                if row_seq >= best_seq:
                    best_seq = row_seq
                    best_result = (
                        int(row['BidQty']),
                        int(row['BidPrice']),
                        int(row['AskQty']),
                        int(row['AskPrice'])
                    )
            
            if not symbol_exists:
                print(f"Error: No data found for symbol {symbol} in file", file=sys.stderr)
                return None
            
            if first_valid_seq and seq_num < first_valid_seq:
                print(f"Error: Requested seq {seq_num} is before available data (first valid seq: {first_valid_seq})", file=sys.stderr)
                return None
            
            if last_valid_seq and seq_num > last_valid_seq:
                print(f"Warning: Requested seq {seq_num} is after last available data (last seq: {last_valid_seq})", file=sys.stderr)
                print("Returning most recent BBO", file=sys.stderr)
            
            return best_result
    
    except FileNotFoundError:
        print(f"Error: Could not open file: {snapshots_file}", file=sys.stderr)
        return None
    except Exception as e:
        print(f"Error: {e}", file=sys.stderr)
        return None


def query_volume(symbol: int, start_seq: int, end_seq: int) -> Optional[int]:
    """
    Query total trade volume for a symbol in a sequence range
    Returns: total volume or None
    """
    trades_file = 'data/trades.csv'
    
    if start_seq > end_seq:
        print("Error: start_seq must be <= end_seq", file=sys.stderr)
        return None
    
    try:
        with open(trades_file, 'r') as f:
            reader = csv.DictReader(f)
            
            total_volume = 0
            trade_count = 0
            min_seq_found = None
            max_seq_found = 0
            file_min_seq = None
            file_max_seq = 0
            symbol_exists = False
            
            for row in reader:
                row_seq = int(row['SeqNum'])
                row_symbol = int(row['Symbol'])
                row_qty = int(row['TradeQty'])
                
                # Track file range for this symbol
                if row_symbol == symbol:
                    symbol_exists = True
                    if file_min_seq is None or row_seq < file_min_seq:
                        file_min_seq = row_seq
                    if row_seq > file_max_seq:
                        file_max_seq = row_seq
                
                # Check if trade matches criteria
                if row_symbol == symbol and start_seq <= row_seq <= end_seq:
                    total_volume += row_qty
                    trade_count += 1
                    
                    if min_seq_found is None or row_seq < min_seq_found:
                        min_seq_found = row_seq
                    if row_seq > max_seq_found:
                        max_seq_found = row_seq
            
            if not symbol_exists:
                print(f"Error: No trades found for symbol {symbol} in file", file=sys.stderr)
                return None
            
            print(f"Symbol: {symbol}", file=sys.stderr)
            print(f"File Range: [{file_min_seq}, {file_max_seq}]", file=sys.stderr)
            print(f"Requested Range: [{start_seq}, {end_seq}]", file=sys.stderr)
            
            # Check if requested range is outside file data
            if end_seq < file_min_seq:
                print("Warning: Requested range is entirely before available data", file=sys.stderr)
            elif start_seq > file_max_seq:
                print("Warning: Requested range is entirely after available data", file=sys.stderr)
            elif start_seq < file_min_seq or end_seq > file_max_seq:
                print("Warning: Requested range partially outside available data", file=sys.stderr)
            
            if trade_count > 0:
                print(f"Actual Range Found: [{min_seq_found}, {max_seq_found}]", file=sys.stderr)
            
            print(f"Trades Found: {trade_count}", file=sys.stderr)
            print(f"Total Volume: {total_volume}", file=sys.stderr)
            
            return total_volume
    
    except FileNotFoundError:
        print(f"Error: Could not open file: {trades_file}", file=sys.stderr)
        return None
    except Exception as e:
        print(f"Error: {e}", file=sys.stderr)
        return None


def print_usage(program_name: str):
    print("Usage:", file=sys.stderr)
    print(f"  {program_name} volume <symbol> <start_seq> <end_seq>", file=sys.stderr)
    print(f"    Calculates total trade volume for <symbol> where start_seq <= seq_num <= end_seq", file=sys.stderr)
    print(f"    Example: {program_name} volume 1 181883590 181883600", file=sys.stderr)
    print("", file=sys.stderr)
    print(f"  {program_name} bbo <symbol> <seq_num>", file=sys.stderr)
    print(f"    Returns the BBO at or before <seq_num> for <symbol>", file=sys.stderr)
    print(f"    Output: bid_qty bid_price ask_qty ask_price", file=sys.stderr)
    print(f"    Example: {program_name} bbo 1 188985660", file=sys.stderr)


def main():
    if len(sys.argv) < 2:
        print_usage(sys.argv[0])
        return 1
    
    command = sys.argv[1]
    
    if command == "volume":
        if len(sys.argv) < 5:
            print("Error: volume command requires <symbol> <start_seq> <end_seq>", file=sys.stderr)
            print_usage(sys.argv[0])
            return 1
        
        symbol = int(sys.argv[2])
        start_seq = int(sys.argv[3])
        end_seq = int(sys.argv[4])
        
        result = query_volume(symbol, start_seq, end_seq)
        if result is None:
            return 1
        
        # Print only the result to stdout (for bot consumption)
        print(result)
        return 0
    
    elif command == "bbo":
        print("Querying BBO...", file=sys.stdout)
        if len(sys.argv) < 4:
            print("Error: bbo command requires <symbol> <seq_num>", file=sys.stderr)
            print_usage(sys.argv[0])
            return 1
        
        symbol = int(sys.argv[2])
        seq_num = int(sys.argv[3])
        
        result = query_bbo(symbol, seq_num)
        if result is None:
            return 1
        
        bid_qty, bid_price, ask_qty, ask_price = result
        
        # Print in NDFEX bot format: bid_qty bid_price ask_qty ask_price
        print(f"{bid_qty} {bid_price} {ask_qty} {ask_price}")
        return 0
    
    else:
        print(f"Error: Unknown command '{command}'", file=sys.stderr)
        print_usage(sys.argv[0])
        return 1


if __name__ == '__main__':
    sys.exit(main())
