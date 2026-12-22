"""Read the ten local demo registers once. Only Modbus function 03 is used."""
import argparse
import socket
import struct
import sys

EXPECTED = (36, 420, 102, 103, 104, 105, 106, 107, 108, 109)
# Transaction 1, Modbus protocol, six bytes left, Unit 1, function 03,
# first offset 0, quantity 10.
REQUEST = bytes.fromhex("00 01 00 00 00 06 01 03 00 00 00 0A")


def read_exact(sock, count):
    result = bytearray()
    while len(result) < count:
        chunk = sock.recv(count - len(result))
        if not chunk:
            raise ValueError("对端提前关闭连接，请检查模拟器是否选择了 Modbus TCP/IP。")
        result.extend(chunk)
    return result


def read_demo(port):
    with socket.create_connection(("127.0.0.1", port), timeout=3) as sock:
        sock.sendall(REQUEST)
        transaction, protocol, length, unit = struct.unpack(">HHHB", read_exact(sock, 7))
        if (transaction, protocol, unit) != (1, 0, 1) or not 2 <= length <= 254:
            raise ValueError("响应头与请求不匹配，请确认 Unit ID = 1 和 Modbus TCP/IP 模式。")
        pdu = read_exact(sock, length - 1)
        if len(pdu) == 2 and pdu[0] == 0x83:
            raise ValueError(f"设备返回异常码 0x{pdu[1]:02X}。请检查保持寄存器是否覆盖偏移 0 到 9。")
        if len(pdu) != 22 or pdu[:2] != bytes([3, 20]):
            raise ValueError("返回数据类型或数量不正确，预期为 10 个保持寄存器。")
        return struct.unpack(">10H", pdu[2:])


def main():
    parser = argparse.ArgumentParser(description="只读验证本机模拟设备的 10 个保持寄存器。")
    parser.add_argument("port", type=int, choices=(502, 1502), default=1502, nargs="?")
    parser.add_argument("--temp", type=int, default=36, help="预期的温度值")
    parser.add_argument("--pressure", type=int, default=420, help="预期的压力值")
    args = parser.parse_args()
    port = args.port
    expected = (args.temp, args.pressure) + EXPECTED[2:]
    try:
        values = read_demo(port)
    except ConnectionRefusedError:
        print(f"无法连接 127.0.0.1:{port}。请确认模拟器已开始监听，端口一致。")
        return 1
    except socket.timeout:
        print("等待超时。请检查模拟器的 Unit ID、连接方式和端口。")
        return 1
    except (OSError, ValueError) as error:
        print(f"检查未通过。{error}")
        return 1

    print(" ".join(str(v) for v in values))
    if values != expected:
        print("已收到响应，以下数值与预期的读数有差异。")
        for offset, (got, want) in enumerate(zip(values, expected)):
            if got != want:
                print(f"偏移 {offset}，收到 {got}，预期 {want}")
        return 2
    print("PASS   10/10")
    return 0


if __name__ == "__main__":
    sys.exit(main())
