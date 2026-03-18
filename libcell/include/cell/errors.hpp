/// @file cell/errors.hpp
/// @brief Cell 错误体系
#pragma once

#include <stdexcept>
#include <string>

namespace cell {

/// 容器错误基类
class CellError : public std::runtime_error {
  public:
    using std::runtime_error::runtime_error;
};

/// 容器创建失败
class CellCreateError : public CellError {
  public:
    CellCreateError(const std::string& cell_id, const std::string& reason)
        : CellError("Cell create failed [" + cell_id + "]: " + reason),
          cell_id_(cell_id) {}
    const std::string& cell_id() const { return cell_id_; }

  private:
    std::string cell_id_;
};

/// 容器配置错误
class CellConfigError : public CellError {
  public:
    using CellError::CellError;
};

/// 容器未找到
class CellNotFoundError : public CellError {
  public:
    explicit CellNotFoundError(const std::string& cell_id)
        : CellError("Cell not found: " + cell_id), cell_id_(cell_id) {}
    const std::string& cell_id() const { return cell_id_; }

  private:
    std::string cell_id_;
};

/// 非法状态转换
class CellStateError : public CellError {
  public:
    CellStateError(const std::string& cell_id, const std::string& from,
                   const std::string& to)
        : CellError("invalid state transition [" + cell_id + "]: " + from +
                    " -> " + to) {}
};

/// 权限不足
class CellPermissionError : public CellError {
  public:
    using CellError::CellError;
};

} // namespace cell
