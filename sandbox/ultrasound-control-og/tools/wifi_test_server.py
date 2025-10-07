#!/usr/bin/env python3
import socket
import time
import sys
import struct
from datetime import datetime
from collections import defaultdict

def get_local_ip():
    try:
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.connect(('8.8.8.8', 80))
        local_ip = s.getsockname()[0]
        s.close()
        return local_ip
    except Exception as e:
        print(f"Error getting local IP: {e}")
        return None

# Packet header format matching ESP32
HEADER_FORMAT = "IIII"  # 5 uint32: sequence, total_size, offset, data_size
HEADER_SIZE = struct.calcsize(HEADER_FORMAT)

# Recovery protocol
RECOVERY_MAGIC = 0xABCD1234  # Magic number to identify recovery packets
RECOVERY_HEADER_FORMAT = "III"  # magic, start_seq, end_seq
RECOVERY_HEADER_SIZE = struct.calcsize(RECOVERY_HEADER_FORMAT)
MAX_RANGES_PER_REQUEST = 10    # Maximum number of ranges to request at once
RECOVERY_INTERVAL_MS = 100     # How often to check for missing packets
    
# Configuration
HOST = '0.0.0.0'
PORT = 3333
BUFFER_SIZE = 65535
REPORT_INTERVAL = 1.0
TRANSFER_SIZE = 512 * 1024  # 512KB to match ESP32
PACKETS_PER_TRANSFER = 375  # Number of packets for 512KB transfer

class TransferStats:
    def __init__(self):
        self.reset()
    
    def reset(self):
        self.received_packets = {}  # Changed to dict to track attempts
        self.duplicate_packets = 0
        self.out_of_order = 0
        self.last_sequence = -1
        self.bytes_received = 0
        self.packets_received = 0
        self.total_bytes = 0
        self.transfers_completed = 0
        self.current_transfer_start = None
        self.burst_losses = 0
        self.max_burst_loss = 0
        self.retried_packets = 0
        self.max_attempt_seen = 0
        self.transfer_packet_count = 0
        self.last_recovery_time = time.time()
        self.recovery_requests_sent = 0
        self.recovered_packets = 0
    
    def update(self, sequence, data_size, offset, total_size, attempt):
        # Debug transfer boundaries
        if self.transfer_packet_count == 0 or self.transfer_packet_count % 250 == 0:  # Reduced from 1000
            print(f"\nPacket info: seq={sequence}, offset={offset}, size={data_size}, total={total_size}, attempt={attempt}")
        
        # Track transfer boundaries
        if self.current_transfer_start is None:  # First packet or after reset
            self.current_transfer_start = sequence
            self.transfer_packet_count = 0
        
        self.transfer_packet_count += 1
        self.packets_received += 1
        self.bytes_received += data_size
        self.total_bytes += data_size
        
        # Track attempts and retries
        if sequence in self.received_packets:  # Duplicate packet
            prev_attempt = self.received_packets[sequence]
            if attempt != prev_attempt:  # Different attempt number means a retry
                self.retried_packets += 1
            self.duplicate_packets += 1
            self.received_packets[sequence] = max(attempt, prev_attempt)  # Keep highest attempt
        else:
            self.received_packets[sequence] = attempt
        
        self.max_attempt_seen = max(self.max_attempt_seen, attempt)
        
        # Check order and burst losses
        if self.last_sequence != -1:
            if sequence < self.last_sequence:
                self.out_of_order += 1
            elif sequence > self.last_sequence + 1:
                burst_size = sequence - self.last_sequence - 1
                self.burst_losses += 1
                self.max_burst_loss = max(self.max_burst_loss, burst_size)
        
        self.last_sequence = sequence
        
        # Check if transfer completed
        if self.transfer_packet_count >= PACKETS_PER_TRANSFER:  # Complete transfer received
            print(f"\nForce analyzing transfer after {self.transfer_packet_count} packets")
            print(f"Last packet: seq={sequence}, offset={offset}, size={data_size}, total={total_size}, attempt={attempt}")
            self.analyze_transfer()
            self.current_transfer_start = None  # Force new transfer start
    
    def analyze_transfer(self):
        if self.current_transfer_start is None:
            return
            
        # Calculate expected range for this transfer
        transfer_packets = len(self.received_packets)
        if transfer_packets == 0:
            return
            
        print(f"\nAnalyzing transfer:")
        print(f"Transfer packet count: {self.transfer_packet_count}")
        print(f"Unique packets: {transfer_packets}")
        print(f"Current sequence: {self.last_sequence}")
        print(f"First sequence: {self.current_transfer_start}")
        print(f"Sequence range size: {self.last_sequence - self.current_transfer_start + 1}")
        
        expected_packets = set(range(self.current_transfer_start, self.last_sequence + 1))
        received_set = set(self.received_packets.keys())
        missing_packets = expected_packets - received_set
        
        loss_rate = len(missing_packets) * 100.0 / len(expected_packets) if expected_packets else 0
        duplicate_rate = self.duplicate_packets * 100.0 / self.transfer_packet_count if self.transfer_packet_count else 0
        out_of_order_rate = self.out_of_order * 100.0 / self.transfer_packet_count if self.transfer_packet_count else 0
        retry_rate = self.retried_packets * 100.0 / transfer_packets if transfer_packets else 0  # Base retry rate on unique packets
        
        print(f"\n\nTransfer Analysis #{self.transfers_completed + 1}:")
        print(f"Sequence Range: {self.current_transfer_start} -> {self.last_sequence}")
        print(f"Total Packets Expected: {len(expected_packets)}")
        print(f"Packets in Transfer: {self.transfer_packet_count}")
        print(f"Unique Packets: {transfer_packets}")
        print(f"Missing Packets: {len(missing_packets)}")
        print(f"Packet Loss Rate: {loss_rate:.2f}%")
        print(f"Retry Rate: {retry_rate:.2f}%")
        print(f"Max Attempt Seen: {self.max_attempt_seen}")
        print(f"Duplicate Rate: {duplicate_rate:.2f}%")
        print(f"Out of Order Rate: {out_of_order_rate:.2f}%")
        print(f"Burst Losses: {self.burst_losses}")
        print(f"Max Burst Loss: {self.max_burst_loss} packets")
        if missing_packets:
            print(f"Sample Missing Ranges: {self.get_missing_ranges(missing_packets)}")
        print("")  # Extra newline for separation
        
        self.transfers_completed += 1
        self.reset()
    
    def get_missing_ranges(self, missing):
        if not missing:
            return []
        
        missing = sorted(missing)
        ranges = []
        range_start = missing[0]
        prev = missing[0]
        
        for num in missing[1:]:
            if num != prev + 1:
                ranges.append((range_start, prev))
                range_start = num
            prev = num
            
        ranges.append((range_start, prev))
        return ranges

    def check_recovery_needed(self, sock, addr):
        """Check if we need to request recovery of missing packets"""
        current_time = time.time()
        if (current_time - self.last_recovery_time) * 1000 < RECOVERY_INTERVAL_MS:
            return
        
        if self.current_transfer_start is None or self.last_sequence == -1:
            return
            
        # Calculate missing packets
        expected = set(range(self.current_transfer_start, self.last_sequence + 1))
        received = set(self.received_packets.keys())
        missing = expected - received
        
        if not missing:
            return
            
        # Get ranges of missing packets
        ranges = self.get_missing_ranges(missing)
        
        # Send recovery requests (up to MAX_RANGES_PER_REQUEST at a time)
        for i in range(0, len(ranges), MAX_RANGES_PER_REQUEST):
            batch = ranges[i:i + MAX_RANGES_PER_REQUEST]
            for start, end in batch:
                # Prepare recovery request packet
                header = struct.pack(RECOVERY_HEADER_FORMAT, 
                                   RECOVERY_MAGIC, start, end)
                try:
                    sock.sendto(header, addr)
                    self.recovery_requests_sent += 1
                    print(f"\nRequesting recovery for packets {start}-{end}")
                except Exception as e:
                    print(f"\nError sending recovery request: {e}")
        
        self.last_recovery_time = current_time

def main():
    local_ip = get_local_ip()
    if local_ip:
        print("\n=== WiFi Configuration ===")
        print(f"Server IP: {local_ip}")
        print(f"Server Port: {PORT}")
        print("------------------------")
        print(f"Add these to wifi_config.h:")
        print(f"#define SERVER_IP \"{local_ip}\"")
        print(f"#define SERVER_PORT {PORT}")
        print("========================\n")
    
    server_socket = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    server_socket.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 262144)
    
    try:
        server_socket.bind((HOST, PORT))
        print(f"UDP Server listening on {HOST}:{PORT}")
        
        stats = TransferStats()
        start_time = time.time()
        last_report_time = start_time
        last_addr = None
        
        while True:
            try:
                data, addr = server_socket.recvfrom(BUFFER_SIZE)
                last_addr = addr  # Remember sender's address for recovery requests
                
                if len(data) < HEADER_SIZE:
                    print("Received truncated packet")
                    continue
                
                # Parse header
                header = struct.unpack(HEADER_FORMAT, data[:HEADER_SIZE])
                sequence, total_size, offset, data_size, attempt = header
                
                # Update statistics
                stats.update(sequence, data_size, offset, total_size, attempt)
                
                # Check if we need to request recovery of missing packets
                stats.check_recovery_needed(server_socket, last_addr)
                
                current_time = time.time()
                elapsed = current_time - last_report_time
                
                if elapsed >= REPORT_INTERVAL:
                    speed = stats.bytes_received / elapsed
                    mbps = (speed * 8) / 1_000_000
                    
                    # Calculate current transfer stats
                    current_loss_rate = 0
                    current_retry_rate = 0
                    if stats.current_transfer_start is not None and stats.last_sequence > stats.current_transfer_start:
                        expected = set(range(stats.current_transfer_start or 0, stats.last_sequence + 1))
                        received = set(stats.received_packets.keys())
                        current_loss_rate = len(expected - received) * 100.0 / len(expected) if expected else 0
                        current_retry_rate = stats.retried_packets * 100.0 / stats.transfer_packet_count if stats.transfer_packet_count else 0
                    
                    print(f"\rReal-time: {mbps:7.2f} Mbps | "
                          f"Loss: {current_loss_rate:5.2f}% | "
                          f"Retries: {current_retry_rate:5.2f}% | "
                          f"Packets: {stats.transfer_packet_count:6d} | "
                          f"Recovery Reqs: {stats.recovery_requests_sent:4d} | "
                          f"Recovered: {stats.recovered_packets:4d}", 
                          end='', flush=True)
                    
                    stats.bytes_received = 0
                    last_report_time = current_time
                    
            except socket.error as e:
                print(f"\nSocket error while receiving: {e}")
                break
                
    except KeyboardInterrupt:
        print("\nServer shutting down...")
    except Exception as e:
        print(f"Error: {e}")
    finally:
        server_socket.close()

if __name__ == "__main__":
    main() 