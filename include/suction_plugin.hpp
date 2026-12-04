#ifndef SUCTION_PLUGIN_HPP_
#define SUCTION_PLUGIN_HPP_

#include <gz/sim/System.hh>
#include <gz/sim/EntityComponentManager.hh>
#include <gz/sim/Util.hh>
#include <gz/sim/components/Name.hh>
#include <gz/sim/components/Link.hh>
#include <gz/sim/components/Model.hh>
#include <gz/sim/components/ParentEntity.hh>
#include <gz/sim/components/DetachableJoint.hh>
#include <gz/msgs/boolean.pb.h>
#include <gz/transport/Node.hh>

#include <string>
#include <mutex>
#include <atomic>

namespace ignition
{
namespace gazebo
{

/// \brief Sistema de Gazebo que simula una ventosa: al recibir "true" en el
/// topic de control busca la caja mas cercana al link de referencia
/// (elevator_carriage_link, que contiene la ventosa fusionada) y las une con
/// un joint fijo detachable. Al recibir "false" elimina el joint.
class SuctionPlugin : public System,
                      public ISystemConfigure,
                      public ISystemPreUpdate
{
public:
  SuctionPlugin();
  ~SuctionPlugin() override = default;

  void Configure(
      const Entity &_entity,
      const std::shared_ptr<const sdf::Element> &_sdf,
      EntityComponentManager &_ecm,
      EventManager &_eventMgr) override;

  void PreUpdate(const UpdateInfo &_info, EntityComponentManager &_ecm) override;

private:
  /// \brief Callback del topic de Ignition con las ordenes de succion.
  void OnSuctionCmd(const gz::msgs::Boolean &_msg);

  /// \brief Localiza el link de referencia (elevator_carriage_link).
  bool FindSuctionLink(EntityComponentManager &_ecm);

  /// \brief Devuelve el link de la caja mas cercana dentro del alcance.
  Entity FindNearestCajaLink(EntityComponentManager &_ecm);

  /// \brief Crea el joint detachable con la caja mas cercana.
  void CreateSuctionJoint(EntityComponentManager &_ecm);

  /// \brief Elimina el joint detachable actual.
  void RemoveSuctionJoint(EntityComponentManager &_ecm);

  // Parametros leidos del SDF
  std::string suctionLinkName{"elevator_carriage_link"};
  std::string cajaLinkName{"link"};
  std::string controlTopic{"/suction_cmd"};
  int numCajas{30};
  double maxDistance{0.40};

  // Entidades de Gazebo
  Entity worldEntity{kNullEntity};
  Entity suctionLinkEntity{kNullEntity};
  Entity suctionJointEntity{kNullEntity};

  // Estado de la succion
  std::atomic<bool> suctionActive{false};
  bool pendingActivate{false};
  bool pendingDeactivate{false};

  // Mutex para proteger los comandos pendientes (callback vs PreUpdate)
  std::mutex cmdMutex;

  // Nodo de Ignition para suscribirse al topic de control
  std::unique_ptr<gz::transport::Node> node;
};

}  // namespace gazebo
}  // namespace ignition

#endif  // SUCTION_PLUGIN_HPP_
