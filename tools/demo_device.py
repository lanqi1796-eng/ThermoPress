"""本机只读 Modbus TCP 模拟器。可调温度、压力并模拟故障。"""
import argparse
import socketserver
import struct
import threading

LOCK = threading.Lock()
REGISTERS = [36, 420, 102, 103, 104, 105, 106, 107, 108, 109]
ACTIONS = ("timeout", "error", "short", "drop", "ok")
next_action = "ok"
remaining = 0


def sample():
    global next_action, remaining
    with LOCK:
        mode = next_action
        if remaining > 0:
            remaining -= 1
            if not remaining:
                next_action = "ok"
        return mode, list(REGISTERS)


class Device(socketserver.StreamRequestHandler):
    def handle(self):
        try:
            while True:
                header = self.rfile.read(7)
                if len(header) != 7:
                    return
                tid, protocol, size, unit = struct.unpack(">HHHB", header)
                if protocol != 0 or not 2 <= size <= 254:
                    return
                pdu = self.rfile.read(size - 1)
                if len(pdu) != size - 1:
                    return
                if unit != 1:
                    continue
                if pdu[0] != 3:
                    response = bytes([pdu[0] | 0x80, 1])
                elif len(pdu) != 5:
                    response = bytes([0x83, 3])
                else:
                    start, count = struct.unpack(">HH", pdu[1:])
                    if not 1 <= count <= 125:
                        response = bytes([0x83, 3])
                    elif start + count > len(REGISTERS):
                        response = bytes([0x83, 2])
                    else:
                        mode, values = sample()
                        print(f"FC03   start={start}   count={count}   mode={mode}   T={values[0]}   P={values[1]}",
                              flush=True)
                        if mode == "timeout":
                            continue
                        if mode == "drop":
                            return
                        if mode == "error":
                            response = bytes([0x83, 2])
                        else:
                            n = 1 if mode == "short" else count
                            response = bytes([3, 2 * n]) + struct.pack(
                                f">{n}H", *values[start:start+n])
                self.wfile.write(struct.pack(">HHHB", tid, 0, len(response) + 1, unit)
                                 + response)
        except ConnectionError:
            pass


def commands(server):
    global next_action, remaining
    while True:
        try:
            line = input().strip().lower()
        except (EOFError, OSError):
            return
        if line in ("q", "quit"):
            server.shutdown()
            return
        parts = line.split()
        if line in ACTIONS or line in ("timeout3", "silent"):
            with LOCK:
                next_action = "timeout" if line in ("timeout3", "silent") else line
                remaining = {"timeout3": 3, "silent": -1}.get(line, 1)
            print(f"下一次读取使用 {line}。输入 ok 可取消故障。", flush=True)
            continue
        try:
            values = [int(part) for part in parts]
            if len(values) not in (1, 2) or any(not 0 <= v <= 65535 for v in values):
                raise ValueError
        except ValueError:
            print("请输入温度或空格分隔的温度和压力（0 至 65535），或输入故障命令。", flush=True)
            continue
        with LOCK:
            REGISTERS[:len(values)] = values
            print(f"温度 {REGISTERS[0]}，压力 {REGISTERS[1]}，下次采样生效。", flush=True)


def main():
    parser = argparse.ArgumentParser(description="仅监听 127.0.0.1，提供 10 个保持寄存器。")
    parser.add_argument("port", type=int, choices=(502, 1502), nargs="?", default=1502)
    port = parser.parse_args().port
    try:
        with socketserver.ThreadingTCPServer(("127.0.0.1", port), Device) as server:
            server.daemon_threads = True
            print(f"Listening on 127.0.0.1:{port}   Unit ID 1", flush=True)
            print("输入 51 改温度，或输入 51 720 同时改温度和压力。\n"
                  "timeout / error / short / drop 影响下一次读取。timeout3 连续丢三次。\n"
                  "silent 持续不回应，ok 恢复，q 退出。", flush=True)
            threading.Thread(target=commands, args=(server,), daemon=True).start()
            server.serve_forever(poll_interval=0.1)
    except KeyboardInterrupt:
        print("模拟器已停止。")
    except OSError as exc:
        raise SystemExit(f"无法监听端口 {port}。请检查端口是否被占用。{exc}")


if __name__ == "__main__":
    main()
