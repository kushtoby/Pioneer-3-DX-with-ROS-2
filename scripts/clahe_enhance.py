#!/usr/bin/env python3
"""
CLAHE enhancement node — accepts both raw and compressed input.
Set input_compressed:=true to subscribe to CompressedImage.
"""

import rclpy
from rclpy.node import Node
from sensor_msgs.msg import Image, CompressedImage
from cv_bridge import CvBridge
import cv2
import numpy as np


class ClaheEnhancer(Node):
    def __init__(self):
        super().__init__('clahe_enhancer')

        self.declare_parameter('input_topic',      '/oak/rgb/image_raw/compressed')
        self.declare_parameter('output_topic',     '/oak/rgb/image_enhanced')
        self.declare_parameter('input_compressed', True)
        self.declare_parameter('clip_limit',       6.0)
        self.declare_parameter('tile_size',        4)

        in_topic    = self.get_parameter('input_topic').value
        out_topic   = self.get_parameter('output_topic').value
        compressed  = self.get_parameter('input_compressed').value

        self.bridge_ = CvBridge()
        self.pub_    = self.create_publisher(Image, out_topic, 5)

        if compressed:
            self.sub_ = self.create_subscription(
                CompressedImage, in_topic, self.cb_compressed, 5)
            self.get_logger().info(f'CLAHE (compressed): {in_topic} → {out_topic}')
        else:
            self.sub_ = self.create_subscription(
                Image, in_topic, self.cb_raw, 5)
            self.get_logger().info(f'CLAHE (raw): {in_topic} → {out_topic}')

    def _process(self, bgr, header):
        clip  = self.get_parameter('clip_limit').value
        tiles = int(self.get_parameter('tile_size').value)

        lab = cv2.cvtColor(bgr, cv2.COLOR_BGR2LAB)
        l, a, b = cv2.split(lab)
        clahe = cv2.createCLAHE(clipLimit=clip, tileGridSize=(tiles, tiles))
        l_eq  = clahe.apply(l)
        bgr_out = cv2.cvtColor(cv2.merge([l_eq, a, b]), cv2.COLOR_LAB2BGR)

        out_msg = self.bridge_.cv2_to_imgmsg(bgr_out, encoding='bgr8')
        out_msg.header = header
        self.pub_.publish(out_msg)

    def cb_compressed(self, msg: CompressedImage):
        try:
            buf = np.frombuffer(msg.data, dtype=np.uint8)
            bgr = cv2.imdecode(buf, cv2.IMREAD_COLOR)
            if bgr is None:
                return
            self._process(bgr, msg.header)
        except Exception as e:
            self.get_logger().warn(f'CLAHE error: {e}')

    def cb_raw(self, msg: Image):
        try:
            bgr = self.bridge_.imgmsg_to_cv2(msg, desired_encoding='bgr8')
            self._process(bgr, msg.header)
        except Exception as e:
            self.get_logger().warn(f'CLAHE error: {e}')


def main(args=None):
    rclpy.init(args=args)
    node = ClaheEnhancer()
    try:
        rclpy.spin(node)
    except KeyboardInterrupt:
        pass
    finally:
        node.destroy_node()
        rclpy.shutdown()


if __name__ == '__main__':
    main()
