#include "suction_plugin.hpp"

#include <gz/plugin/Register.hh>

#include <limits>
#include <string>

using namespace ignition;
using namespace gazebo;

///////////////////////////////////////////////////////////////
SuctionPlugin::SuctionPlugin()
{
}

///////////////////////////////////////////////////////////////
void SuctionPlugin::Configure(
    const Entity &_entity,
    const std::shared_ptr<const sdf::Element> &_sdf,
    EntityComponentManager &/*_ecm*/,
    EventManager &/*_eventMgr*/)
{
  // Entidad del mundo (el plugin se declara a nivel de <world>)
  this->worldEntity = _entity;

  // Leer parametros del SDF con valores por defecto
  this->suctionLinkName =
      _sdf->Get<std::string>("suction_link", this->suctionLinkName).first;
  this->cajaLinkName =
      _sdf->Get<std::string>("caja_link", this->cajaLinkName).first;
  this->controlTopic =
      _sdf->Get<std::string>("control_topic", this->controlTopic).first;
  this->numCajas = _sdf->Get<int>("num_cajas", this->numCajas).first;
  this->maxDistance =
      _sdf->Get<double>("max_distance", this->maxDistance).first;

  // Suscribirse al topic de Ignition para recibir ordenes de succion
  this->node = std::make_unique<gz::transport::Node>();
  if (!this->node->Subscribe(
          this->controlTopic, &SuctionPlugin::OnSuctionCmd, this))
  {
    ignerr << "[SuctionPlugin] No se pudo suscribir al topic ["
           << this->controlTopic << "]" << std::endl;
    return;
  }

  ignmsg << "[SuctionPlugin] Configurado. Topic: " << this->controlTopic
         << " | link ventosa: " << this->suctionLinkName
         << " | cajas: " << this->numCajas
         << " | distancia max: " << this->maxDistance << " m" << std::endl;
}

///////////////////////////////////////////////////////////////
void SuctionPlugin::PreUpdate(
    const UpdateInfo &/*_info*/, EntityComponentManager &_ecm)
{
  // Localizar el link de la ventosa si aun no se ha hecho
  if (this->suctionLinkEntity == kNullEntity)
  {
    this->FindSuctionLink(_ecm);
  }

  // Procesar comandos pendientes
  std::lock_guard<std::mutex> lock(this->cmdMutex);
  if (this->pendingActivate)
  {
    this->pendingActivate = false;
    this->CreateSuctionJoint(_ecm);
  }
  if (this->pendingDeactivate)
  {
    this->pendingDeactivate = false;
    this->RemoveSuctionJoint(_ecm);
  }
}

///////////////////////////////////////////////////////////////
void SuctionPlugin::OnSuctionCmd(const gz::msgs::Boolean &_msg)
{
  std::lock_guard<std::mutex> lock(this->cmdMutex);
  if (_msg.data())
  {
    this->pendingActivate = true;
    this->pendingDeactivate = false;
    ignmsg << "[SuctionPlugin] Orden: ACTIVAR succion" << std::endl;
  }
  else
  {
    this->pendingDeactivate = true;
    this->pendingActivate = false;
    ignmsg << "[SuctionPlugin] Orden: DESACTIVAR succion" << std::endl;
  }
}

///////////////////////////////////////////////////////////////
bool SuctionPlugin::FindSuctionLink(EntityComponentManager &_ecm)
{
  auto entity = _ecm.EntityByComponents(
      components::Link(), components::Name(this->suctionLinkName));
  if (entity != kNullEntity)
  {
    this->suctionLinkEntity = entity;
    ignmsg << "[SuctionPlugin] Link de ventosa encontrado: "
           << this->suctionLinkName << " (id " << entity << ")" << std::endl;
    return true;
  }
  return false;
}

///////////////////////////////////////////////////////////////
Entity SuctionPlugin::FindNearestCajaLink(EntityComponentManager &_ecm)
{
  if (this->suctionLinkEntity == kNullEntity)
  {
    return kNullEntity;
  }

  // Pose MUNDIAL real de la ventosa (las poses locales no sirven aqui)
  const gz::math::Pose3d suctionWorldPose =
      worldPose(this->suctionLinkEntity, _ecm);

  double minDistance = std::numeric_limits<double>::max();
  Entity nearestLink = kNullEntity;
  std::string nearestName;

  for (int i = 1; i <= this->numCajas; ++i)
  {
    const std::string cajaModelName = "caja_" + std::to_string(i);

    // Modelo de la caja
    auto cajaModel = _ecm.EntityByComponents(
        components::Model(), components::Name(cajaModelName));
    if (cajaModel == kNullEntity)
    {
      continue;
    }

    // Link "link" perteneciente a ese modelo
    auto cajaLink = _ecm.EntityByComponents(
        components::Link(), components::ParentEntity(cajaModel),
        components::Name(this->cajaLinkName));
    if (cajaLink == kNullEntity)
    {
      continue;
    }

    const gz::math::Pose3d cajaWorldPose = worldPose(cajaLink, _ecm);
    const double distance =
        (cajaWorldPose.Pos() - suctionWorldPose.Pos()).Length();

    if (distance < minDistance && distance < this->maxDistance)
    {
      minDistance = distance;
      nearestLink = cajaLink;
      nearestName = cajaModelName;
    }
  }

  if (nearestLink != kNullEntity)
  {
    ignmsg << "[SuctionPlugin] Caja mas cercana: " << nearestName
           << " a " << minDistance << " m" << std::endl;
  }

  return nearestLink;
}

///////////////////////////////////////////////////////////////
void SuctionPlugin::CreateSuctionJoint(EntityComponentManager &_ecm)
{
  if (this->suctionJointEntity != kNullEntity)
  {
    ignmsg << "[SuctionPlugin] Ya hay una caja cogida" << std::endl;
    return;
  }

  if (this->suctionLinkEntity == kNullEntity)
  {
    this->FindSuctionLink(_ecm);
  }
  if (this->suctionLinkEntity == kNullEntity)
  {
    ignwarn << "[SuctionPlugin] Link de ventosa no disponible todavia"
            << std::endl;
    return;
  }

  auto cajaLink = this->FindNearestCajaLink(_ecm);
  if (cajaLink == kNullEntity)
  {
    ignwarn << "[SuctionPlugin] No hay ninguna caja dentro del alcance ("
            << this->maxDistance << " m)" << std::endl;
    return;
  }

  // Crear la entidad del joint detachable. Este es el mecanismo oficial de
  // Gazebo Sim para unir dos links de modelos distintos en runtime.
  this->suctionJointEntity = _ecm.CreateEntity();
  _ecm.CreateComponent(
      this->suctionJointEntity,
      components::DetachableJoint(
          {this->suctionLinkEntity, cajaLink, "fixed"}));

  this->suctionActive = true;
  ignmsg << "[SuctionPlugin] SUCCION ACTIVADA: joint fijo creado ("
         << this->suctionLinkEntity << " <-> " << cajaLink << ")"
         << std::endl;
}

///////////////////////////////////////////////////////////////
void SuctionPlugin::RemoveSuctionJoint(EntityComponentManager &_ecm)
{
  if (this->suctionJointEntity == kNullEntity)
  {
    ignmsg << "[SuctionPlugin] No hay ninguna caja cogida que soltar"
           << std::endl;
    return;
  }

  _ecm.RequestRemoveEntity(this->suctionJointEntity);
  this->suctionJointEntity = kNullEntity;
  this->suctionActive = false;
  ignmsg << "[SuctionPlugin] SUCCION DESACTIVADA: joint eliminado"
         << std::endl;
}

// Registrar el plugin como sistema de Gazebo (System + interfaces)
IGNITION_ADD_PLUGIN(
    ignition::gazebo::SuctionPlugin,
    ignition::gazebo::System,
    ignition::gazebo::ISystemConfigure,
    ignition::gazebo::ISystemPreUpdate
)

IGNITION_ADD_PLUGIN_ALIAS(
    ignition::gazebo::SuctionPlugin,
    "suction_plugin"
)
