#!/usr/bin/env python3
import socket
import time
import sys
import struct
import argparse
import os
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

def get_all_local_ips():
    """Get all local IP addresses to help with configuration"""
    import netifaces
    addresses = []
    for interface in netifaces.interfaces():
        try:
            if_addresses = netifaces.ifaddresses(interface)
            if netifaces.AF_INET in if_addresses:
                for link in if_addresses[netifaces.AF_INET]:
                    addresses.append((interface, link['addr']))
        except Exception as e:
            print(f"Error getting addresses for {interface}: {e}")
    return addresses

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
        # Track client addresses
        self.client_addresses = set()
    
    def process_packet(self, data, addr, socket_obj=None):
        # Track client address
        self.client_addresses.add(addr)
        
        # Send an acknowledgment packet back to the sender
        if socket_obj:
            try:
                # Use a simple integer as ACK (0xACK is not valid, use a real integer)
                ack_packet = struct.pack("I", 0xABCD1234)  # Simple ACK packet
                socket_obj.sendto(ack_packet, addr)
                # Only print ACK messages occasionally
                if self.packets_received % 50 == 0:
                    print(f"Sent ACK to {addr[0]}:{addr[1]}")
            except Exception as e:
                print(f"Error sending ACK: {e}")
        
        if len(data) < HEADER_SIZE:
            print(f"Received truncated packet from {addr}")
            return
        
        # Parse header
        try:
            header = struct.unpack(HEADER_FORMAT, data[:HEADER_SIZE])
            sequence, total_size, offset, data_size = header
            
            # Validate packet fields to filter out garbage packets
            if (sequence > 1000000 or 
                total_size > 1000000 or 
                offset > 1000000 or 
                data_size > 65536 or
                data_size != len(data) - HEADER_SIZE):
                print(f"Ignoring suspicious packet: seq={sequence}, size={total_size}, offset={offset}, data_size={data_size} from {addr[0]}:{addr[1]}")
                return
            
            # Only print packet details for first packet, sequence wraps, or every 50th packet
            if (sequence == 0 or 
                (self.last_sequence != -1 and sequence < 32 and self.last_sequence > 200) or 
                sequence % 50 == 0):
                print(f"Received packet: seq={sequence}, size={total_size}, offset={offset}, data_size={data_size} from {addr[0]}:{addr[1]}")
        except struct.error as e:
            print(f"Error unpacking header: {e}")
            return
        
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
            try:
                sample = struct.unpack_from('H', payload, i * 2)[0]
                self.validator.validate_sample(sample)
            except struct.error as e:
                print(f"Error unpacking sample at index {i}: {e}")
                break

def main():
    parser = argparse.ArgumentParser(description='UDP Echo Server for ESP32 Ultrasound')
    parser.add_argument('--ip', help='IP address to bind to (default: 0.0.0.0 - all interfaces)')
    parser.add_argument('--port', type=int, default=5555, help='Port to listen on (default: 5555)')
    parser.add_argument('--buffer', type=int, default=262144, help='Socket receive buffer size in bytes (default: 262144)')
    parser.add_argument('--debug', action='store_true', help='Enable debug mode with more verbose output')
    args = parser.parse_args()
    
    # Get bind address
    bind_ip = args.ip if args.ip else '0.0.0.0'
    bind_port = args.port
    
    # Get local IP for configuration
    local_ip = get_local_ip()
    
    # Print configuration information
    print("\n=== WiFi Echo Server Configuration ===")
    print(f"Listening on: {bind_ip}:{bind_port}")
    
    if local_ip:
        print(f"\nYour local IP address: {local_ip}")
        print("\nTo configure the ESP32, update these in wifi/config.h:")
        print(f"#define UDP_SERVER_IP \"{local_ip}\"")
        print(f"#define UDP_PORT {bind_port}")
    
    # Show all available IP addresses to help with configuration
    try:
        import netifaces
        print("\nAll available network interfaces:")
        for interface, ip in get_all_local_ips():
            print(f"  {interface}: {ip}")
    except ImportError:
        print("\nInstall 'netifaces' package for more network interface information:")
        print("  pip install netifaces")
    
    print("\n=====================================")
    
    # Create and configure socket
    try:
        server_socket = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        server_socket.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, args.buffer)
        server_socket.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        
        # Bind socket
        server_socket.bind((bind_ip, bind_port))
        print(f"UDP Server listening on {bind_ip}:{bind_port}")
        
        # Set a timeout so we can handle keyboard interrupts more gracefully
        server_socket.settimeout(1.0)
        
        # Send a broadcast packet to announce our presence
        try:
            announce_socket = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
            announce_socket.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
            announce_message = b"ESP32_ECHO_SERVER_READY"
            announce_socket.sendto(announce_message, ('255.255.255.255', args.port))
            print("Sent broadcast announcement")
        except Exception as e:
            print(f"Could not send broadcast announcement: {e}")
        
        # Initialize stats
        stats = TransferStats()
        
        # Track last ping time and stats reporting time
        last_ping_time = time.time()
        last_stats_time = time.time()
        ping_interval = 5.0  # seconds
        stats_interval = 1.0  # seconds
        
        # Variables for speed calculation
        bytes_since_last_report = 0
        packets_since_last_report = 0
        
        # Main receive loop
        try:
            while True:
                try:
                    # Receive data
                    data, addr = server_socket.recvfrom(args.buffer)
                    data_len = len(data)
                    
                    # Update counters for speed calculation
                    bytes_since_last_report += data_len
                    packets_since_last_report += 1
                    
                    # Process the packet without printing every packet
                    stats.process_packet(data, addr, server_socket)
                    
                    # Calculate and display transfer speed periodically
                    current_time = time.time()
                    if current_time - last_stats_time >= stats_interval:
                        elapsed = current_time - last_stats_time
                        
                        # Calculate speed
                        bytes_per_second = bytes_since_last_report / elapsed
                        packets_per_second = packets_since_last_report / elapsed
                        mbps = (bytes_per_second * 8) / 1_000_000  # Convert to Mbps
                        
                        # Print speed statistics
                        print(f"\rSpeed: {mbps:.2f} Mbps ({bytes_per_second:.0f} B/s, {packets_per_second:.1f} packets/s) | "
                              f"Total: {stats.bytes_received} bytes in {stats.packets_received} packets | "
                              f"Seq: {stats.min_sequence}-{stats.max_sequence}", end="")
                        sys.stdout.flush()
                        
                        # Reset counters
                        bytes_since_last_report = 0
                        packets_since_last_report = 0
                        last_stats_time = current_time
                    
                    # Send periodic ping and print detailed stats
                    if current_time - last_ping_time > ping_interval:
                        # Print a newline to separate from the speed display
                        print()
                        
                        for client_addr in stats.client_addresses:
                            try:
                                ping_packet = b"PING"
                                server_socket.sendto(ping_packet, client_addr)
                                print(f"Sent PING to {client_addr[0]}:{client_addr[1]}")
                            except Exception as e:
                                print(f"Error sending PING to {client_addr}: {e}")
                        last_ping_time = current_time
                        
                        # Print periodic detailed stats
                        print("\n=== Transfer Statistics ===")
                        print(f"Packets received: {stats.packets_received}")
                        print(f"Bytes received: {stats.bytes_received:,} ({stats.bytes_received/1024/1024:.2f} MB)")
                        print(f"Duplicate packets: {stats.duplicate_packets}")
                        print(f"Out of order packets: {stats.out_of_order}")
                        print(f"Sequence range: {stats.min_sequence} - {stats.max_sequence}")
                        print(f"Missing sequences: {len(stats.missing_sequences)}")
                        print(f"Connected clients: {len(stats.client_addresses)}")
                        for client in stats.client_addresses:
                            print(f"  {client[0]}:{client[1]}")
                        print("===========================\n")
                        
                except socket.timeout:
                    # This is expected due to our timeout setting
                    pass
                
        except KeyboardInterrupt:
            print("\nServer stopped by user")
            
        finally:
            # Print final stats
            print("\n=== Final Transfer Statistics ===")
            print(f"Packets received: {stats.packets_received}")
            print(f"Bytes received: {stats.bytes_received}")
            print(f"Duplicate packets: {stats.duplicate_packets}")
            print(f"Out of order packets: {stats.out_of_order}")
            print(f"Sequence range: {stats.min_sequence} - {stats.max_sequence}")
            print(f"Missing sequences: {len(stats.missing_sequences)}")
            print(f"Images completed: {stats.validator.images_completed}")
            print(f"Ramp errors: {stats.validator.ramp_errors}")
            print("===============================")
    except KeyboardInterrupt:
        print("\nServer shutting down...")
        v = stats.validator
        print("\nFinal Statistics:")
        print(f"Images Completed: {v.images_completed}")
        print(f"Total Ramp Errors: {v.ramp_errors}")
        print(f"Total Samples Processed: {v.total_samples}")
        if stats.client_addresses:
            print("\nConnected clients:")
            for client_addr in stats.client_addresses:
                print(f"  {client_addr[0]}:{client_addr[1]}")
    except Exception as e:
        print(f"Error: {e}")
    finally:
        if 'server_socket' in locals():
            server_socket.close()
        if 'announce_socket' in locals():
            announce_socket.close()

if __name__ == "__main__":
    try:
        main()
    except Exception as e:
        print(f"Fatal error: {e}")
        import traceback
        traceback.print_exc() 