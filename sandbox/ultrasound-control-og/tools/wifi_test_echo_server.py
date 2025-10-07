#!/usr/bin/env python3
import socket
import time
import sys
import struct
from datetime import datetime
from collections import defaultdict

# Constants matching bus_read_echo.c
SAMPLES_PER_SCANLINE = 512
SCANLINES_PER_IMAGE = 64
RAMP_MAX_VALUE = 0x7FFF  # Maximum 15-bit value
TOTAL_IMAGE_SIZE = 2 * SAMPLES_PER_SCANLINE * SCANLINES_PER_IMAGE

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
HEADER_FORMAT = "IIII"  # sequence, total_size, offset, data_size
HEADER_SIZE = struct.calcsize(HEADER_FORMAT)

class ImageValidator:
    def __init__(self):
        self.reset()
    
    def reset(self):
        self.current_scanline = 0
        self.current_sample = 0
        self.total_errors = 0
        self.ramp_errors = 0
        self.images_completed = 0
        self.current_image_errors = 0
        self.bytes_received = 0
        self.packets_received = 0
        self.last_sequence = -1
        self.total_samples = 0
    
    def validate_sample(self, sample):
        """Validate a single 16-bit sample against the expected ramp pattern"""
        expected = ((self.current_sample * RAMP_MAX_VALUE) // SAMPLES_PER_SCANLINE)
        
        if sample != expected:
            self.ramp_errors += 1
            self.current_image_errors += 1
            # if self.ramp_errors % 100 == 0:  # Limit error printing
                # print(f"\nRamp error at scanline {self.current_scanline}, sample {self.current_sample}")
                # print(f"Expected: 0x{expected:04X}, Got: 0x{sample:04X}")
        
        self.current_sample += 1
        self.total_samples += 1
        
        # Check for scanline completion
        if self.current_sample >= SAMPLES_PER_SCANLINE:
            self.current_sample = 0
            self.current_scanline += 1
            
            # Check for image completion
            if self.current_scanline >= SCANLINES_PER_IMAGE:
                self.current_scanline = 0
                self.images_completed += 1
                print(f"\nImage {self.images_completed} completed with {self.current_image_errors} errors")
                self.current_image_errors = 0
        
        return True

class TransferStats:
    def __init__(self):
        self.validator = ImageValidator()
        self.reset()
    
    def reset(self):
        self.received_packets = {}
        self.duplicate_packets = 0
        self.out_of_order = 0
        self.bytes_received = 0
        self.packets_received = 0
        self.last_sequence = -1
        self.min_sequence = float('inf')
        self.max_sequence = -1
        self.missing_sequences = set()
        # New tracking variables
        self.current_image_number = 0
        self.last_offset = 0
        self.offset_sequence_map = {}  # Maps offsets to sequences
        self.sequence_wrap_count = 0
        self.bytes_per_scanline = 4096  # 2048 samples * 2 bytes per sample
    
    def process_packet(self, data):
        if len(data) < HEADER_SIZE:
            print("Received truncated packet")
            return
        
        # Parse header
        header = struct.unpack(HEADER_FORMAT, data[:HEADER_SIZE])
        sequence, total_size, offset, data_size = header
        
        # Track offset to sequence mapping
        self.offset_sequence_map[offset] = sequence
        
        # Detect sequence wrap (new image)
        if self.last_sequence != -1:
            if sequence < 32 and self.last_sequence > 200:  # Assuming wrap happens around these values
                self.sequence_wrap_count += 1
                self.current_image_number += 1
                print(f"\nNew image detected! Image #{self.current_image_number} (Sequence wrapped from {self.last_sequence} to {sequence})")
        
        # Calculate current scanline from offset
        current_scanline = offset // self.bytes_per_scanline
        
        # Update sequence tracking
        self.min_sequence = min(self.min_sequence, sequence)
        self.max_sequence = max(self.max_sequence, sequence)
        
        # Update basic stats
        self.packets_received += 1
        self.bytes_received += len(data) - HEADER_SIZE
        
        # Check sequence
        if sequence in self.received_packets:
            self.duplicate_packets += 1
        else:
            self.received_packets[sequence] = True
            # Update missing sequences
            if self.min_sequence != float('inf'):
                expected_sequences = set(range(self.min_sequence, self.max_sequence + 1))
                self.missing_sequences = expected_sequences - set(self.received_packets.keys())
        
        if sequence != 0 and sequence < self.last_sequence and (self.last_sequence - sequence) > 200:
            self.out_of_order += 1
            print(f"\nOut of order packet: got {sequence} after {self.last_sequence}")
        
        self.last_sequence = sequence
        self.last_offset = offset
        
        # Process the actual data samples
        payload = data[HEADER_SIZE:]
        sample_count = len(payload) // 2  # 16-bit samples
        
        for i in range(sample_count):
            sample = struct.unpack_from('H', payload, i * 2)[0]
            self.validator.validate_sample(sample)

def main():
    local_ip = get_local_ip()
    if local_ip:
        print("\n=== WiFi Configuration ===")
        print(f"Server IP: {local_ip}")
        print(f"Server Port: 5555")
        print("------------------------")
        print(f"Add these to wifi_config.h:")
        print(f"#define SERVER_IP \"{local_ip}\"")
        print(f"#define SERVER_PORT 5555")
        print("========================\n")
    
    server_socket = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    server_socket.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 262144)
    
    try:
        server_socket.bind(('0.0.0.0', 5555))
        print("UDP Server listening on 0.0.0.0:5555")
        
        stats = TransferStats()
        start_time = time.time()
        last_report_time = start_time
        
        while True:
            try:
                data, addr = server_socket.recvfrom(65535)
                stats.process_packet(data)
                
                current_time = time.time()
                elapsed = current_time - last_report_time
                
                if elapsed >= 1.0:  # Report every second
                    speed = stats.bytes_received / elapsed
                    mbps = (speed * 8) / 1_000_000
                    
                    v = stats.validator
                    error_rate = 0
                    if v.packets_received > 0:
                        error_rate = (v.ramp_errors) * 100.0 / v.packets_received
                    
                    # Calculate sequence stats
                    seq_range = f"{stats.min_sequence}-{stats.max_sequence}"
                    if stats.min_sequence == float('inf'):
                        seq_range = "N/A"
                    
                    # Print in multiple lines for better readability
                    print(f"\rTransfer: {mbps:7.2f} Mbps | "
                          f"Images (Seq Wrap): {stats.current_image_number:4d} | "
                          f"Scanline: {stats.last_offset//stats.bytes_per_scanline:3d}/{SCANLINES_PER_IMAGE:3d}")
                    
                    print(f"Sequence: {seq_range:>12} | "
                          f"Offset: 0x{stats.last_offset:08x} | "
                          f"Errors: {error_rate:5.2f}% | "
                          f"Duplicates: {stats.duplicate_packets:4d}")
                    
                    # Print missing sequence information if any
                    if stats.missing_sequences:
                        missing_count = len(stats.missing_sequences)
                        if missing_count > 0:
                            print(f"Missing {missing_count} sequences in range {min(stats.missing_sequences)}-{max(stats.missing_sequences)}")
                            if missing_count < 10:  # Only show details for small numbers of missing packets
                                print(f"Missing: {sorted(stats.missing_sequences)}")
                    
                    # Periodically show offset-sequence mapping (every 10 seconds)
                    if int(current_time) % 10 == 0:
                        print("\nOffset-Sequence mapping sample:")
                        sorted_offsets = sorted(list(stats.offset_sequence_map.items())[:5])  # Show first 5 mappings
                        for off, seq in sorted_offsets:
                            print(f"Offset: 0x{off:08x} -> Sequence: {seq}")
                        stats.offset_sequence_map.clear()  # Clear to avoid memory growth
                    
                    stats.bytes_received = 0
                    last_report_time = current_time
                    
                    stats.min_sequence = float('inf')
                    stats.max_sequence = -1
                    
            except socket.error as e:
                print(f"\nSocket error while receiving: {e}")
                break
                
    except KeyboardInterrupt:
        print("\nServer shutting down...")
        v = stats.validator
        print("\nFinal Statistics:")
        print(f"Images Completed: {v.images_completed}")
        print(f"Total Ramp Errors: {v.ramp_errors}")
    except Exception as e:
        print(f"Error: {e}")
    finally:
        server_socket.close()

if __name__ == "__main__":
    main() 