#pragma once
#include <QMainWindow>
#include <QImage>
#include <QTimer>
#include <QObject>
#include <QCheckBox>
#include <QSlider>
#include <QPushButton>
#include <QLineEdit>
#include <QLabel>
#include <mutex>
#include <vector>
#include <atomic>
#include <thread>
#include <fcntl.h>
#include <unistd.h>
#include <linux/joystick.h>

#include <rclcpp/rclcpp.hpp>
#include <sensor_msgs/msg/image.hpp>
#include <sensor_msgs/msg/compressed_image.hpp>
#include <sensor_msgs/msg/laser_scan.hpp>
#include <geometry_msgs/msg/twist.hpp>
#include <std_msgs/msg/string.hpp>
#include <std_srvs/srv/trigger.hpp>

#include "pioneer_dashboard_app/lidar_widget.hpp"

namespace pioneer_dashboard_app {

class VideoCanvas : public QWidget {
  Q_OBJECT
public:
  explicit VideoCanvas(QWidget* parent = nullptr);
  void setFrontFrame(const QImage& img);
  void setRearFrame(const QImage& img);
  void setPipEnabled(bool en) { pip_enabled_ = en; update(); }
  void setPipScale(float s)   { pip_scale_ = s;    update(); }

protected:
  void paintEvent(QPaintEvent* e) override;

private:
  std::mutex m_;
  QImage front_, rear_;
  bool  pip_enabled_{true};
  float pip_scale_{0.25f};
};

// v2: LiDAR fills the canvas; front/rear cameras stacked as PiP top-right.
// The plot is fitted to the area left of the PiP column, so tiles never cover scan points.
class LidarPipCanvas : public QWidget {
  Q_OBJECT
public:
  explicit LidarPipCanvas(QWidget* parent = nullptr);
  void setFrontFrame(const QImage& img);
  void setRearFrame(const QImage& img);
  void setScan(const sensor_msgs::msg::LaserScan& scan);

protected:
  void paintEvent(QPaintEvent* e) override;

private:
  std::mutex m_;
  QImage front_, rear_;
  float angle_min_{0.f};
  float angle_inc_{0.f};
  float range_max_{10.f};
  std::vector<float> ranges_;
  float pip_scale_{0.25f};
};

class DashboardWindow : public QMainWindow {
  Q_OBJECT
public:
  enum class Layout { V1, V2 };
  explicit DashboardWindow(std::shared_ptr<rclcpp::Node> node, Layout layout = Layout::V1);
  ~DashboardWindow();

private:
  void setupUi();
  void setupRos();
  void setTorchButtonState(bool is_on);
  void setRecordingState(bool is_recording);

  // Operator event publisher helper
  void publishEvent(const std::string& event);

  // ROS callbacks
  void frontImgCb(const sensor_msgs::msg::Image::SharedPtr msg);
  void frontCompCb(const sensor_msgs::msg::CompressedImage::SharedPtr msg);
  void rearImgCb(const sensor_msgs::msg::Image::SharedPtr msg);
  void scanCb(const sensor_msgs::msg::LaserScan::SharedPtr msg);

  // Teleop
  enum class DriveCmd { STOP, FWD, BACK, LEFT, RIGHT };
  void publishStop();
  void publishFromState();

  // Joystick
  void joystickThreadFn();
  void onJoyDrive(DriveCmd cmd);
  void onJoyLinStep(int delta);
  void onJoyAngStep(int delta);
  void onJoyStop();
  void onJoyTorch();
  void onJoyReconnect();
  void onJoyStartTrial();

  // PS4 DualShock 4 mapping (confirmed via jstest, product 054C:09CC)
  static constexpr int JOY_DEADZONE      = 4000;
  static constexpr int JOY_AXIS_LX       = 0;  // left stick X:  left=-32767, right=+32767
  static constexpr int JOY_AXIS_LY       = 1;  // left stick Y:  up=-32767,   down=+32767
  static constexpr int JOY_AXIS_L2       = 2;  // L2 analog:     rest=-32767, pressed=+32767
  static constexpr int JOY_AXIS_R2       = 5;  // R2 analog:     rest=-32767, pressed=+32767
  static constexpr int JOY_AXIS_DPADX    = 6;  // D-pad X:       left=-32767, right=+32767
  static constexpr int JOY_AXIS_DPADY    = 7;  // D-pad Y:       up=-32767,   down=+32767
  static constexpr int JOY_BTN_X         = 0;  // Cross (✕)    -> torch
  static constexpr int JOY_BTN_O         = 1;  // Circle (○)   -> stop
  static constexpr int JOY_BTN_SQ        = 2;  // Square (□)   -> acquire/end
  static constexpr int JOY_BTN_TRI       = 3;  // Triangle (△) -> reconnect
  static constexpr int JOY_BTN_L1        = 4;  // L1 -> lin speed -
  static constexpr int JOY_BTN_R1        = 5;  // R1 -> lin speed +
  static constexpr int JOY_ANG_THRESHOLD = 16000; // L2/R2 half-press threshold

  int                 joy_fd_{-1};
  std::thread         joy_thread_;
  std::atomic<bool>   joy_running_{false};
  DriveCmd            joy_last_drive_{DriveCmd::STOP};

private slots:
  void onApplyTopics();
  void onTeleopTick();
  void onRenderTick();
  void onFwdPressed();   void onFwdReleased();
  void onBackPressed();  void onBackReleased();
  void onLeftPressed();  void onLeftReleased();
  void onRightPressed(); void onRightReleased();
  void onStopClicked();

private:
  std::shared_ptr<rclcpp::Node> node_;
  Layout layout_{Layout::V1};

  // ROS interfaces
  rclcpp::Publisher<geometry_msgs::msg::Twist>::SharedPtr              cmd_pub_;
  rclcpp::Publisher<std_msgs::msg::String>::SharedPtr                  event_pub_;
  rclcpp::Subscription<sensor_msgs::msg::Image>::SharedPtr             front_sub_;
  rclcpp::Subscription<sensor_msgs::msg::CompressedImage>::SharedPtr   front_comp_sub_;
  rclcpp::Subscription<sensor_msgs::msg::Image>::SharedPtr             rear_sub_;
  rclcpp::Subscription<sensor_msgs::msg::LaserScan>::SharedPtr         scan_sub_;
  rclcpp::Client<std_srvs::srv::Trigger>::SharedPtr                    torch_client_;
  rclcpp::Client<std_srvs::srv::Trigger>::SharedPtr                    torch_off_client_;
  rclcpp::Client<std_srvs::srv::Trigger>::SharedPtr                    rec_start_client_;
  rclcpp::Client<std_srvs::srv::Trigger>::SharedPtr                    rec_stop_client_;

  bool torch_is_on_{false};
  bool recording_{false};

  // Latest-only image/scan buffers
  std::mutex              img_mtx_;
  QImage                  latest_front_;
  QImage                  latest_rear_;
  std::atomic<bool>       new_front_{false};
  std::atomic<bool>       new_rear_{false};

  std::mutex              scan_mtx_;
  sensor_msgs::msg::LaserScan latest_scan_;
  std::atomic<bool>       new_scan_{false};

  // UI widgets
  VideoCanvas* video_{nullptr};
  LidarWidget* lidar_{nullptr};
  LidarPipCanvas* lidar_pip_{nullptr};   // v2 only
  QPushButton* torch_btn_{nullptr};
  QPushButton* rec_btn_{nullptr};
  QLineEdit*   front_topic_{nullptr};
  QLineEdit*   rear_topic_{nullptr};
  QLineEdit*   scan_topic_{nullptr};
  QLineEdit*   cmdvel_topic_{nullptr};
  QPushButton* apply_{nullptr};
  QLabel*      joy_status_{nullptr};
  QCheckBox*   enable_teleop_{nullptr};
  QSlider*     lin_slider_{nullptr};
  QSlider*     ang_slider_{nullptr};
  QPushButton* fwd_{nullptr};
  QPushButton* back_{nullptr};
  QPushButton* left_{nullptr};
  QPushButton* right_{nullptr};
  QPushButton* stop_{nullptr};

  QTimer teleop_timer_;
  QTimer render_timer_;
  DriveCmd drive_{DriveCmd::STOP};
};

} // namespace pioneer_dashboard_app
