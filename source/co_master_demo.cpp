//====================================================================================================================//
// File:          co_master_demo.cpp                                                                                  //
// Description:   CANopen master demo class                                                                           //
//                                                                                                                    //
// Copyright (C) MicroControl GmbH & Co. KG                                                                           //
// 53844 Troisdorf - Germany                                                                                          //
// www.microcontrol.net                                                                                               //
//                                                                                                                    //
//--------------------------------------------------------------------------------------------------------------------//
// Redistribution and use in source and binary forms, with or without modification, are permitted provided that the   //
// following conditions are met:                                                                                      //
// 1. Redistributions of source code must retain the above copyright notice, this list of conditions, the following   //
//    disclaimer and the referenced file 'LICENSE'.                                                                   //
// 2. Redistributions in binary form must reproduce the above copyright notice, this list of conditions and the       //
//    following disclaimer in the documentation and/or other materials provided with the distribution.                //
// 3. Neither the name of MicroControl nor the names of its contributors may be used to endorse or promote products   //
//    derived from this software without specific prior written permission.                                           //
//                                                                                                                    //
// Licensed under the Apache License, Version 2.0 (the "License"); you may not use this file except in compliance     //
// with the License.                                                                                                  //
// You may obtain a copy of the License at                                                                            //
//                                                                                                                    //
//    http://www.apache.org/licenses/LICENSE-2.0                                                                      //
//                                                                                                                    //
// Unless required by applicable law or agreed to in writing, software distributed under the License is distributed   //
// on an "AS IS" BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied. See the License for  //
// the specific language governing permissions and limitations under the License.                                     //                                                                                  //
//                                                                                                                    //
//====================================================================================================================//





/*--------------------------------------------------------------------------------------------------------------------*\
** Include files                                                                                                      **
**                                                                                                                    **
\*--------------------------------------------------------------------------------------------------------------------*/

#include <QtCore/QCoreApplication>
#include <QtCore/QCommandLineParser>
#include <QtCore/QDebug>

#include "qco_event.hpp"
#include "co_master_demo.hpp"

#include <signal.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <unistd.h>


/*--------------------------------------------------------------------------------------------------------------------*\
** Definitions                                                                                                        **
**                                                                                                                    **
\*--------------------------------------------------------------------------------------------------------------------*/

#define  TIMER_CYCLE_PERIOD         ((uint32_t)     10)        // timer period in milli-seconds



#ifndef  VERSION_MAJOR
#define  VERSION_MAJOR                       1
#endif

#ifndef  VERSION_MINOR
#define  VERSION_MINOR                       0
#endif

#ifndef  VERSION_BUILD
#define  VERSION_BUILD                       0
#endif


/*--------------------------------------------------------------------------------------------------------------------*\
** Internal functions                                                                                                 **
**                                                                                                                    **
\*--------------------------------------------------------------------------------------------------------------------*/

static int   setup_signal_handler(void);


/*--------------------------------------------------------------------------------------------------------------------*\
** Static member variables                                                                                            **
**                                                                                                                    **
\*--------------------------------------------------------------------------------------------------------------------*/
int32_t  CoMasterDemo::aslSigHupFdP[]  = {0, 0};
int32_t  CoMasterDemo::aslSigIntFdP[]  = {0, 0};
int32_t  CoMasterDemo::aslSigTermFdP[] = {0, 0};

uint8_t  CoMasterDemo::ubDigitalOutputP = 0;


static const ComPdoMapping_ts atsTrmPdoMapListC[] =
{
   //----------------------------------------------------------------
   // start entry
   //
   {
      .ulMapEntry  = 0x00000000,
      .pvdData     = nullptr,
      .pfnHandler  = nullptr
   },

   {
      .ulMapEntry  = 0x20010108,
      .pvdData     = &CoMasterDemo::ubDigitalOutputP,
      .pfnHandler  = nullptr
   },

   //----------------------------------------------------------------
   // last entry
   //
   {
      .ulMapEntry  = 0xFFFFFFFF,
      .pvdData     = nullptr,
      .pfnHandler  = nullptr
   }
};


//--------------------------------------------------------------------------------------------------------------------//
// ComMgrUserInit()                                                                                                   //
//                                                                                                                    //
//--------------------------------------------------------------------------------------------------------------------//
ComStatus_tv ComMgrUserInit(uint8_t ubNetV)
{
   Q_UNUSED(ubNetV);


   return (eCOM_ERR_NONE);
}



//--------------------------------------------------------------------------------------------------------------------//
// main()                                                                                                             //
//                                                                                                                    //
//--------------------------------------------------------------------------------------------------------------------//
int main(int argc, char *argv[])
{
   QCoreApplication clAppT(argc, argv);
   QCoreApplication::setApplicationName("canopen-demo");
   
   //---------------------------------------------------------------------------------------------------
   // get application version 
   //
   QString clVersionT;
   clVersionT += QString("%1.").arg(VERSION_MAJOR);
   clVersionT += QString("%1.").arg(VERSION_MINOR, 2, 10, QLatin1Char('0'));
   clVersionT += QString("%1,").arg(VERSION_BUILD, 2, 10, QLatin1Char('0'));
   clVersionT += " build on ";
   clVersionT += __DATE__;
   QCoreApplication::setApplicationVersion(clVersionT);


   //---------------------------------------------------------------------------------------------------
   // create the main class
   //
   CoMasterDemo clMainT;

   //---------------------------------------------------------------------------------------------------
   // connect the signal between application and main class for quit
   //
   QObject::connect(&clMainT, &CoMasterDemo::finished,         &clAppT,  &QCoreApplication::quit);
   

   //---------------------------------------------------------------------------------------------------
   // This code will start the messaging engine in QT and in 10 ms it will start the execution of the
   // clMainT.runCmdParser() routine.
   //
   QTimer::singleShot(10, &clMainT, SLOT(runCmdParser()));

   clAppT.exec();
}


//--------------------------------------------------------------------------------------------------------------------//
// CoMasterDemo::CoMasterDemo()                                                                                       //
//                                                                                                                    //
//--------------------------------------------------------------------------------------------------------------------//
CoMasterDemo::CoMasterDemo()
{
   ubCanChannelP   = eCP_CHANNEL_1;
   ubNetworkP      = eCOM_NET_1;
   ubMasterNodeIdP = 127;

   uwHeartbeatTimeP = 0;


   //---------------------------------------------------------------------------------------------------
   // connect events of CANopen master library to server
   //
   connectComEvents();

   //---------------------------------------------------------------------------------------------------
   // connect the cyclic timer to the event handler
   //
   connect(&clTimerP, &QTimer::timeout, this, &CoMasterDemo::onTimerEvent);


   //---------------------------------------------------------------------------------------------------
   // Initialisation of socket handler for Linux
   //
   if (::socketpair(AF_UNIX, SOCK_STREAM, 0, aslSigHupFdP) > 0)
   {
      qFatal("Couldn't create HUP socketpair");
   }

   if (::socketpair(AF_UNIX, SOCK_STREAM, 0, aslSigIntFdP) > 0)
   {
      qFatal("Couldn't create INT socketpair");
   }

   if (::socketpair(AF_UNIX, SOCK_STREAM, 0, aslSigTermFdP) > 0)
   {
      qFatal("Couldn't create TERM socketpair");
   }

   pclSigHupP = new QSocketNotifier(aslSigHupFdP[1], QSocketNotifier::Read, this);
   connect(pclSigHupP, &QSocketNotifier::activated, this, &CoMasterDemo::onSigHup);

   pclSigIntP = new QSocketNotifier(aslSigIntFdP[1], QSocketNotifier::Read, this);
   connect(pclSigIntP, &QSocketNotifier::activated, this, &CoMasterDemo::onSigInt);

   pclSigTermP = new QSocketNotifier(aslSigTermFdP[1], QSocketNotifier::Read, this);
   connect(pclSigTermP, &QSocketNotifier::activated, this, &CoMasterDemo::onSigTerm);

}


//--------------------------------------------------------------------------------------------------------------------//
// CoMasterDemo::~CoMasterDemo()                                                                                      //
//                                                                                                                    //
//--------------------------------------------------------------------------------------------------------------------//
CoMasterDemo::~CoMasterDemo()
{


}

//--------------------------------------------------------------------------------------------------------------------//
// CoMasterDemo::configureDigitalModule()                                                                             //
//                                                                                                                    //
//--------------------------------------------------------------------------------------------------------------------//
void  CoMasterDemo::configureDigitalModule(uint8_t ubNetV, uint8_t ubNodeIdV)
{
   //---------------------------------------------------------------------------------------------------
   // We use ComSdoWriteObject() to configure two object dictionary entries by one call. After
   // the configuration is done, the handler onSdoEventObjectReady() is called. The object marker
   // is evaluated in this handler (is set to eOBJECT_MARKER_DIGITAL_CONFIG).
   //
   ulConfigObjectCountP    = 2;
   ulConfigIdentifierP     = 0x333;    // identifier value is 0x333
   ulConfigPortDirectionP  = 0xFF;     // set all terminals to output
   
   uint8_t ubSdoClientT = ComSdoGetClient(ubNetV);
   ComSdoWriteObject(ubNetV, ubSdoClientT, ubNodeIdV, &atsConfigDigitalP[0], &ulConfigObjectCountP);

   //---------------------------------------------------------------------------------------------------
   // Configure a TPDO on the uMIC.200 controller which has a DLC value of 1. The PDO is triggered
   // when ComPdoTrmMapEvent() is called. 
   //
   ComPdoConfig(ubNetV, 0, ePDO_DIR_TRM, 0x333, 1, ePDO_TYPE_EVENT_PROFILE, 0);
   ComPdoEnable(ubNetV, 0, ePDO_DIR_TRM, 1);

   //---------------------------------------------------------------------------------------------------
   // Add list of mappable objects
   //
   ComPdoAddMappingList(ubNetV, nullptr, atsTrmPdoMapListC);


   //---------------------------------------------------------------------------------------------------
   // Setup a mapping for TPDO1
   //
   ComPdoTrmMapEnable(ubNetV, 0, 0);                 // disable mapping
   ComPdoTrmMapAdd(   ubNetV, 0, 0, 0x20010108);     // 2001:01h
   ComPdoTrmMapEnable(ubNetV, 0, 1);                 // enable mapping, 1 entry
}


//--------------------------------------------------------------------------------------------------------------------//
// CoMasterDemo::connectComEvents()                                                                                   //
// connect events generated by the CANopen Master library to this class                                               //
//--------------------------------------------------------------------------------------------------------------------//
void  CoMasterDemo::connectComEvents(void)
{

   QCoEvent *  pclCoEventT = QCoEvent::instance();

   connect(pclCoEventT, &QCoEvent::comEmcyConsEventReceive,     this, &CoMasterDemo::onEmcyConsEventReceive);

   connect(pclCoEventT, &QCoEvent::comLssEventReceive,          this, &CoMasterDemo::onLssEventReceive);

   connect(pclCoEventT, &QCoEvent::comMgrEventBus,              this, &CoMasterDemo::onMgrEventBus);

   connect(pclCoEventT, &QCoEvent::comNmtEventHeartbeat,        this, &CoMasterDemo::onNmtEventHeartbeat);

   connect(pclCoEventT, &QCoEvent::comNmtEventMasterDetection,  this, &CoMasterDemo::onNmtEventMasterDetection);

   connect(pclCoEventT, &QCoEvent::comNmtEventStateChange,      this, &CoMasterDemo::onNmtEventStateChange);

   connect(pclCoEventT, &QCoEvent::comPdoEventReceive,          this, &CoMasterDemo::onPdoEventReceive);

   connect(pclCoEventT, &QCoEvent::comPdoEventTimeout,          this, &CoMasterDemo::onPdoEventTimeout);

   connect(pclCoEventT, &QCoEvent::comObjectEventReady,         this, &CoMasterDemo::onObjectEventReady);

   connect(pclCoEventT, &QCoEvent::comObjectEventTimeout,       this, &CoMasterDemo::onObjectEventTimeout);
}


//--------------------------------------------------------------------------------------------------------------------//
// CoMasterDemo::onEmcyConsEventReceive()                                                                             //
//                                                                                                                    //
//--------------------------------------------------------------------------------------------------------------------//
void  CoMasterDemo::onEmcyConsEventReceive(uint8_t ubNetV, uint8_t ubNodeIdV)
{
   uint16_t          uwEmcyConsCountT = 0;
   CpCanMsg_ts       tsEmcyMessageT;
   uint8_t           ubNodeIdFromIdT;
   uint16_t          uwEmcyCodeT;
   uint8_t           ubErrorRegisterT;

   //---------------------------------------------------------------------------------------------------
   // This handler is called upon reception of an EMCY. In this example we read EMCY messages from the
   // receive queue until the queue is empty. In this example we do not care for the node-ID of the
   // producer.
   //
   (void) ubNodeIdV;

   ComEmcyConsQueueCount(ubNetV, &uwEmcyConsCountT);
   while (uwEmcyConsCountT > 0)
   {
      //-------------------------------------------------------------------------------------------
      // Clear CAN frame structure, the frame format does not matter here
      //
      CpMsgInit(&tsEmcyMessageT, CP_MSG_FORMAT_CBFF);
      ComEmcyConsQueueFetch(ubNetV, &tsEmcyMessageT);
      uwEmcyConsCountT--;


      //-------------------------------------------------------------------------------------------
      // extract the node-ID from the identifier
      //
      ubNodeIdFromIdT   = (uint8_t) (CpMsgGetIdentifier(&tsEmcyMessageT) - 0x80U);
      uwEmcyCodeT       = CpMsgGetData(&tsEmcyMessageT, 1);
      uwEmcyCodeT     <<= 8;
      uwEmcyCodeT      |= CpMsgGetData(&tsEmcyMessageT, 0);
      ubErrorRegisterT  = CpMsgGetData(&tsEmcyMessageT, 2);
      fprintf(stdout, "can%d: NID %03d - EMCY code %04X, error register value %d\n",
              ubNetV, ubNodeIdFromIdT, uwEmcyCodeT, ubErrorRegisterT);

   }
   
}


//--------------------------------------------------------------------------------------------------------------------//
// CoMasterDemo::onLssEventReceive()                                                                                  //
//                                                                                                                    //
//--------------------------------------------------------------------------------------------------------------------//
void  CoMasterDemo::onLssEventReceive(uint8_t ubNetV, uint8_t ubLssProtocolV)
{
   Q_UNUSED(ubLssProtocolV);


}


//--------------------------------------------------------------------------------------------------------------------//
// CoMasterDemo::onMgrEventBus()                                                                                      //
//                                                                                                                    //
//--------------------------------------------------------------------------------------------------------------------//
void  CoMasterDemo::onMgrEventBus(uint8_t ubNetV, CpState_ts * ptsBusStateV)
{
   Q_UNUSED(ptsBusStateV);


}


//--------------------------------------------------------------------------------------------------------------------//
// CoMasterDemo::onNmtEventActiveMaster()                                                                             //
//                                                                                                                    //
//--------------------------------------------------------------------------------------------------------------------//
void  CoMasterDemo::onNmtEventActiveMaster( uint8_t ubNetV, uint8_t ubPriorityV, uint8_t ubNodeIdV)
{
   Q_UNUSED(ubPriorityV);
   Q_UNUSED(ubNodeIdV);


}


//--------------------------------------------------------------------------------------------------------------------//
// CoMasterDemo::onNmtEventHeartbeat()                                                                                //
//                                                                                                                    //
//--------------------------------------------------------------------------------------------------------------------//
void  CoMasterDemo::onNmtEventHeartbeat(uint8_t ubNetV, uint8_t ubNodeIdV)
{
   //-----------------------------------------------------------------------------------------
   // show infomratiin the heartbeat consumer got an issue
   //
   fprintf(stdout, "can%d: NID %03d - missing heartbeat, try to reset node .. \n\n", ubNetV, ubNodeIdV);


   //-----------------------------------------------------------------------------------------
   // If the node is still there: send a NMT reset node command and try to get it again
   //
   ComNmtSetNodeState(ubNetV, ubNodeIdV, eCOM_NMT_STATE_RESET_NODE);

}


//--------------------------------------------------------------------------------------------------------------------//
// CoMasterDemo::onNmtEventIdCollision()                                                                              //
//                                                                                                                    //
//--------------------------------------------------------------------------------------------------------------------//
void  CoMasterDemo::onNmtEventIdCollision(uint8_t ubNetV)
{
}


//--------------------------------------------------------------------------------------------------------------------//
// CoMasterDemo::onNmtEventMasterDetection()                                                                          //
//                                                                                                                    //
//--------------------------------------------------------------------------------------------------------------------//
void  CoMasterDemo::onNmtEventMasterDetection(uint8_t ubNetV, uint8_t ubResultV)
{

   //----------------------------------------------------------------------------------------------
   // In case of timeout: we are the active CANopen master
   //
   if (ubResultV == eCOM_NMT_DETECT_TIMEOUT)
   {
      fprintf(stdout, "I am the active Master.\n");

      //--------------------------------------------------------------------------------------
      // reset all nodes
      //
      ComNmtSetNodeState(ubNetV, 0, eCOM_NMT_STATE_RESET_COM);

      //--------------------------------------------------------------------------------------
      // set the SYNC cycle time
      //
      ComSyncSetCycleTime(ubNetV, ulSyncTimeP);
      ComSyncEnable(ubNetV, 1);

      //--------------------------------------------------------------------------------------
      // Enable EMCY consumer queue
      //
      ComEmcyConsQueueEnable(ubNetV);
   }
   else
   {
      fprintf(stdout, "Another CANopen Master is active on the bus, e.g. the Comet daemon.\n");
      fprintf(stdout, "Disable the other CANopen Master first, for Comet daemon:\n");
      fprintf(stdout, "   sudo systemctrl stop umic-comet\n");
      emit finished();
   }
   

}


//--------------------------------------------------------------------------------------------------------------------//
// CoMasterDemo::onNmtEventStateChange()                                                                              //
//                                                                                                                    //
//--------------------------------------------------------------------------------------------------------------------//
void  CoMasterDemo::onNmtEventStateChange( uint8_t ubNetV, uint8_t ubNodeIdV, uint8_t ubNmtEventV)
{
   switch(ubNmtEventV)
   {
      case eCOM_NMT_STATE_BOOTUP:
         fprintf(stdout, "can%d: NID %03d - received boot-up message\n",            ubNetV, ubNodeIdV);
         
         //-----------------------------------------------------------------------------------
         // store node.ID of device in FIFO for later processing
         //
         clDeviceFifoP.enqueue(ubNodeIdV);
         break;

      case eCOM_NMT_STATE_PREOPERATIONAL:
         fprintf(stdout, "can%d: NID %03d - switched to pre-operational state\n",   ubNetV, ubNodeIdV);
         break;

      case eCOM_NMT_STATE_OPERATIONAL:
         fprintf(stdout, "can%d: NID %03d - switched to operational state\n",       ubNetV, ubNodeIdV);
         break;

      case eCOM_NMT_STATE_STOPPED:
         fprintf(stdout, "can%d: NID %03d - switched to stopped state\n",           ubNetV, ubNodeIdV);
         break;

      default:

         break;
   }
}


//--------------------------------------------------------------------------------------------------------------------//
// CoMasterDemo::onPdoEventReceive()                                                                                  //
//                                                                                                                    //
//--------------------------------------------------------------------------------------------------------------------//
void  CoMasterDemo::onPdoEventReceive(uint8_t ubNetV, uint16_t uwPdoV)
{
   fprintf(stdout, "can%d: PDO %03d - \n",           ubNetV, uwPdoV);
}


//--------------------------------------------------------------------------------------------------------------------//
// CoMasterDemo::onPdoEventTimeout()                                                                                  //
//                                                                                                                    //
//--------------------------------------------------------------------------------------------------------------------//
void  CoMasterDemo::onPdoEventTimeout(uint8_t ubNetV, uint16_t uwPdoNumV)
{

}

//--------------------------------------------------------------------------------------------------------------------//
// CoMasterDemo::onSdoEventObjectReady()                                                                              //
//                                                                                                                    //
//--------------------------------------------------------------------------------------------------------------------//
void  CoMasterDemo::onObjectEventReady(uint8_t ubNetV, uint8_t ubNodeIdV, CoObject_ts * ptsCoObjV, uint32_t ulAbortV)
{
   uint16_t uwDeviceHeartbeatT = 500;

   switch (ptsCoObjV->ubMarker)
   {
      //-------------------------------------------------------------------------------------------
      // configuration of digital I/O module of starter-kit done
      //
      case eOBJECT_MARKER_DIGITAL_CONFIG:
         ComNodeSetHbProdTime(ubNetV,  ubNodeIdV, uwDeviceHeartbeatT);
         btDigitalModuleFoundP = true;
         break;

      //-------------------------------------------------------------------------------------------
      // device has been scanned, print some infomation
      //
      case eCOM_OBJECT_MARKER_NODE_GET_INFO:
      {
         showModuleIdentity(ubNetV, ubNodeIdV);

         //-----------------------------------------------------------------------------------
         // identify the digital I/O module of the starter-kit by vendor-ID and product code
         //
         if ( (atsComNodeP[ubNodeIdV - 1].ulIdx1018_VI == 0x0000000E) &&
              (((atsComNodeP[ubNodeIdV - 1].ulIdx1018_PC) / 1000) == 1286) )
         {
            configureDigitalModule(ubNetV, ubNodeIdV);
         }
         else
         {
            ComNodeSetHbProdTime(ubNetV,  ubNodeIdV, uwDeviceHeartbeatT);
         }

         break;
      }

      //-------------------------------------------------------------------------------------------
      // heartbeat has been configured, now setup the consumer heartbeat time inside the master
      // and remove the device from the scan queue.
      //
      case eCOM_OBJECT_MARKER_NODE_SET_HEARTBEAT:
      {
         ComNmtSetHbConsTime(ubNetV, ubNodeIdV, uwDeviceHeartbeatT * 3);

         clDeviceFifoP.dequeue();
         btSdoActiveP = false;

         //-----------------------------------------------------------------------------------
         // set node to operational
         //
         ComNmtSetNodeState(ubNetV, ubNodeIdV, eCOM_NMT_STATE_OPERATIONAL);
         ComEmcyConsEnable(ubNetV, ubNodeIdV, 1);
         break;
      }

      default:
      {
         break;
      }
   }

}


//--------------------------------------------------------------------------------------------------------------------//
// CoMasterDemo::onSdoEventProgress()                                                                                 //
//                                                                                                                    //
//--------------------------------------------------------------------------------------------------------------------//
void  CoMasterDemo::onObjectEventProgress(uint8_t ubNetV, uint8_t ubNodeIdV, CoObject_ts * ptsCoObjV, uint32_t ulByteCntV)
{

}


//--------------------------------------------------------------------------------------------------------------------//
// CoMasterDemo::onSdoEventTimeout()                                                                                  //
//                                                                                                                    //
//--------------------------------------------------------------------------------------------------------------------//
void  CoMasterDemo::onObjectEventTimeout(uint8_t ubNetV, uint8_t ubNodeIdV, CoObject_ts * ptsCoObjV)
{
   if (ptsCoObjV != NULL)
   {
      fprintf( stdout, "can%d: NID %03d - SDO timeout condition, object %04Xh:%02Xh\n", ubNetV, ubNodeIdV,  
               ptsCoObjV->uwIndex, ptsCoObjV->ubSubIndex);


   }
   btSdoActiveP = false;

}


//--------------------------------------------------------------------------------------------------------------------//
// CoMasterDemo::onSigHup()                                                                                           //
// handle the SIGHUP signal                                                                                           //
//--------------------------------------------------------------------------------------------------------------------//
void CoMasterDemo::onSigHup(void)
{
   if (pclSigHupP != nullptr)
   {
      pclSigHupP->setEnabled(false);

      char chValuesT;
      ssize_t tvSizeT = ::read(aslSigHupFdP[1], &chValuesT, sizeof(chValuesT));

      if (tvSizeT > 0)
      {

         //-------------------------------------------------------------------------------------------
         // stop the demo
         //
         stop();

      }

      pclSigHupP->setEnabled(true);
   }
}


//--------------------------------------------------------------------------------------------------------------------//
// CoMasterDemo::onSigInt()                                                                                           //
// handle the SIGINT signal                                                                                           //
//--------------------------------------------------------------------------------------------------------------------//
void CoMasterDemo::onSigInt(void)
{

   if (pclSigIntP != nullptr)
   {
      pclSigIntP->setEnabled(false);

      char chValuesT;
      ssize_t tvSizeT = ::read(aslSigIntFdP[1], &chValuesT, sizeof(chValuesT));

      if (tvSizeT > 0)
      {
         //-------------------------------------------------------------------------------------------
         // stop the demo
         //
         stop();
      }

      pclSigIntP->setEnabled(true);
   }


}


//--------------------------------------------------------------------------------------------------------------------//
// CoMasterDemo::onSigTerm()                                                                                          //
// handle the SIGTERM signal                                                                                          //
//--------------------------------------------------------------------------------------------------------------------//
void CoMasterDemo::onSigTerm(void)
{

   if (pclSigTermP != nullptr)
   {
      pclSigTermP->setEnabled(false);

      #if defined(Q_OS_UNIX)
      char chValuesT;
      ssize_t tvSizeT = ::read(aslSigTermFdP[1], &chValuesT, sizeof(chValuesT));

      if (tvSizeT > 0)
      {
         //-------------------------------------------------------------------------------------------
         // stop the demo
         //
         stop();
      }
      #endif

      pclSigTermP->setEnabled(true);
   }


}


//--------------------------------------------------------------------------------------------------------------------//
// CoMasterDemo::onTimerEvent()                                                                                       //
//                                                                                                                    //
//--------------------------------------------------------------------------------------------------------------------//
void CoMasterDemo::onTimerEvent(void)
{
   static uint32_t   ulTenMilliSecondsS = 0;

   //---------------------------------------------------------------------------------------------------
   // Process CAN message handling by the CANopen stack
   //
   ComMgrProcess(ubNetworkP);
   ComMgrNetTimerEvent(ubNetworkP);

   
   //---------------------------------------------------------------------------------------------------
   // check for devices which have not been scanned yet after boot-up message
   //
   if (btSdoActiveP == false)
   {
      if (clDeviceFifoP.isEmpty() == false)
      {
         ComSdoSetTimeout(ubNetworkP, 0, 200);
         ComNodeGetInfo(ubNetworkP, clDeviceFifoP.head());
         btSdoActiveP = true;
      }
   }

   //---------------------------------------------------------------------------------------------------
   // A digital I/O module from the starter-kit has been found. Trigger transmission of configured 
   // TPDO every second here. 
   //
   if (btDigitalModuleFoundP)
   {
      if ((ulTenMilliSecondsS % 100) == 0)
      {
         ubDigitalOutputP++;
         ComPdoTrmMapEvent(ubNetworkP, 0x20010108);     // 2001:01h
      }
   }

   ulTenMilliSecondsS++;
}



//--------------------------------------------------------------------------------------------------------------------//
// CoMasterDemo::runCmdParser()                                                                                       //
//                                                                                                                    //
//--------------------------------------------------------------------------------------------------------------------//
void  CoMasterDemo::runCmdParser(void)
{
   QCommandLineParser   clCmdParserT;

   //---------------------------------------------------------------------------------------------------
   // setup command line parser, options are added in alphabetical order
   //
   clCmdParserT.setApplicationDescription(tr("CANopen Master demo"));


   //---------------------------------------------------------------------------------------------------
   // command line option: -h, --help
   //
   clCmdParserT.addHelpOption();

   
   //---------------------------------------------------------------------------------------------------
   // argument <interface> is required
   //
   clCmdParserT.addPositionalArgument("interface", 
                                      tr("CAN interface, e.g. can1"));

   //---------------------------------------------------------------------------------------------------
   // command line option: --heartbeat-cycle <time>
   //
   QCommandLineOption clOptHeartbeatCycleT("heartbeat-cycle",
         tr("Cycle time for heartbeat service in [ms]"),
         tr("time"));
   clCmdParserT.addOption(clOptHeartbeatCycleT);
   
   //---------------------------------------------------------------------------------------------------
   // command line option: --sync-cycle <time>
   //
   QCommandLineOption clOptSyncCycleT("sync-cycle",
         tr("Cycle time for SYNC service in [ms]"),
         tr("time"));
   clCmdParserT.addOption(clOptSyncCycleT);

   //---------------------------------------------------------------------------------------------------
   // command line option: -v, --version
   //
   clCmdParserT.addVersionOption();


   //---------------------------------------------------------------------------------------------------
   // get the instance of the main application
   //
   QCoreApplication * pclAppT = QCoreApplication::instance();


   //---------------------------------------------------------------------------------------------------
   // Process the actual command line arguments given by the user
   //
   clCmdParserT.process(*pclAppT);
   const QStringList clArgsT = clCmdParserT.positionalArguments();
   if (clArgsT.size() != 1) 
   {
      fprintf(stdout, "%s\n", qPrintable(tr("Error: Must specify CAN interface.\n")));
      clCmdParserT.showHelp(0);
   }

   //---------------------------------------------------------------------------------------------------
   // test format of argument <interface>
   //
   QString clInterfaceT = clArgsT.at(0);
   if (!clInterfaceT.startsWith("can"))
   {
      fprintf(stderr, "%s %s\n", qPrintable(tr("Error: Unknown CAN interface ")), qPrintable(clInterfaceT));
      clCmdParserT.showHelp(0);
   }
   
   //---------------------------------------------------------------------------------------------------
   // convert CAN channel to uint8_t value
   //
   QString clIfNumT = clInterfaceT.right(clInterfaceT.size() - 3);
   bool    btConversionSuccessT;
   int32_t slChannelT = clIfNumT.toInt(&btConversionSuccessT, 10);
   if ((btConversionSuccessT == false) || (slChannelT < 1) || (slChannelT > 2))
   {
      fprintf(stderr, "%s \n\n", qPrintable(tr("Error: CAN interface out of range")));
      clCmdParserT.showHelp(0);
   }
   
   //---------------------------------------------------------------------------------------------------
   // evaluate heartbeat cycle time
   //
   uwHeartbeatTimeP = (uint16_t) clCmdParserT.value(clOptHeartbeatCycleT).toInt(Q_NULLPTR, 10);   

   //---------------------------------------------------------------------------------------------------
   // evaluate SYNC cycle time, the cycle time is given in [ms], convert it to [us] fot he API
   //
   ulSyncTimeP = (uint16_t) clCmdParserT.value(clOptSyncCycleT).toInt(Q_NULLPTR, 10);   
   ulSyncTimeP = ulSyncTimeP * 1000;

   //---------------------------------------------------------------------------------------------------
   // store CAN interface channel (CAN_Channel_e)
   //
   ubCanChannelP = (uint8_t) (slChannelT);


   //---------------------------------------------------------------------------------------------------
   // start demo
   //
   start();
}


//--------------------------------------------------------------------------------------------------------------------//
// CoMasterDemo::showModuleIdentity()                                                                                 //
//                                                                                                                    //
//--------------------------------------------------------------------------------------------------------------------//
void CoMasterDemo::showModuleIdentity(uint8_t ubNetV, uint8_t ubNodeIdV)
{
   uint32_t ulProfileT = atsComNodeP[ubNodeIdV - 1].ulIdx1000_DT;
   char     szVendorT[128];

   ulProfileT = ulProfileT & 0x0000FFFF;  // mask the profile
   
   fprintf(stdout, "can%d: NID %03d - Device profile  : %03d\n", ubNetV, ubNodeIdV, ulProfileT);
   
   fprintf(stdout, "                Error code      : %02d\n", atsComNodeP[ubNodeIdV - 1].ubIdx1001_ER);
   
   if (atsComNodeP[ubNodeIdV - 1].ulIdx1018_VI == 0x0000EU)
   {
      fprintf(stdout, "                Vendor ID       : MicroControl GmbH & Co. KG (%08Xh) \n", 
                                                         atsComNodeP[ubNodeIdV - 1].ulIdx1018_VI);
   
      uint32_t ulProductCodeT = atsComNodeP[ubNodeIdV - 1].ulIdx1018_PC;
      fprintf(stdout, "                Product code    : %02d.%02d.%03d (%08Xh) \n", (ulProductCodeT / 100000), 
                                                                                     ((ulProductCodeT / 1000) % 100),
                                                                                     (ulProductCodeT % 1000),
                                                                                     ulProductCodeT );
      uint32_t ulRevisionStackT = atsComNodeP[ubNodeIdV - 1].ulIdx1018_RN;
      ulRevisionStackT >>= 16;
      uint32_t ulRevisionAppT   = atsComNodeP[ubNodeIdV - 1].ulIdx1018_RN;
      ulRevisionAppT &= 0x0000FFFFU;

      fprintf(stdout, "                Revision number : %d.%02d (application)    \n", ulRevisionAppT / 256,
                                                                                       ulRevisionAppT % 256);
      fprintf(stdout, "                                  %d.%02d (protocol stack) \n", ulRevisionStackT / 256,
                                                                                       ulRevisionStackT % 256);

      fprintf(stdout, "                Serial number   : %d  \n", atsComNodeP[ubNodeIdV - 1].ulIdx1018_SN);
   }
   else
   {
      fprintf(stdout, "                Vendor ID       : %08Xh \n", atsComNodeP[ubNodeIdV - 1].ulIdx1018_VI);
   
      fprintf(stdout, "                Product code    : %08Xh \n", atsComNodeP[ubNodeIdV - 1].ulIdx1018_PC);
   
      fprintf(stdout, "                Revision number : %08Xh \n", atsComNodeP[ubNodeIdV - 1].ulIdx1018_RN);
      fprintf(stdout, "                Serial number   : %08Xh \n", atsComNodeP[ubNodeIdV - 1].ulIdx1018_SN);
   }

   fprintf(stdout, "                Device name     : %s  \n", atsComNodeP[ubNodeIdV - 1].aubIdx1008_DN);
}

//--------------------------------------------------------------------------------------------------------------------//
// CoMasterDemo::signalHandlerHup()                                                                                   //
// handle SIGHUB                                                                                                      //
//--------------------------------------------------------------------------------------------------------------------//
void  CoMasterDemo::signalHandlerHup(int32_t slUnusedV)
{
   Q_UNUSED(slUnusedV);

   fprintf(stdout, "Received a SIGHUP signal \n");
   fflush(stdout);

   char chValueT = 1;
   ssize_t tvSizeT = ::write(aslSigHupFdP[0], &chValueT, sizeof(chValueT));
   if (tvSizeT == 0)
   {
      // avoid compiler warning
   }

}


//--------------------------------------------------------------------------------------------------------------------//
// CoMasterDemo::signalHandlerInt()                                                                                   //
// write a value to the socket for SIGINT                                                                             //
//--------------------------------------------------------------------------------------------------------------------//
void  CoMasterDemo::signalHandlerInt(int32_t slUnusedV)
{
   Q_UNUSED(slUnusedV);
   fprintf(stdout, "Received a SIGINT signal \n");
   fflush(stdout);

   char chValueT = 1;
   ssize_t tvSizeT = ::write(aslSigIntFdP[0], &chValueT, sizeof(chValueT));
   if (tvSizeT == 0)
   {
      // avoid compiler warning
   }

}


//--------------------------------------------------------------------------------------------------------------------//
// CoMasterDemo::signalHandlerTerm()                                                                                  //
// write a value to the socket for SIGTERM                                                                            //
//--------------------------------------------------------------------------------------------------------------------//
void  CoMasterDemo::signalHandlerTerm(int32_t slUnusedV)
{
   Q_UNUSED(slUnusedV);

   fprintf(stdout, "Received a SIGTERM signal \n");
   fflush(stdout);

   char chValueT = 1;
   ssize_t tvSizeT = ::write(aslSigTermFdP[0], &chValueT, sizeof(chValueT));
   if (tvSizeT == 0)
   {
      // avoid compiler warning
   }

}


//--------------------------------------------------------------------------------------------------------------------//
// CoMasterDemo::start()                                                                                              //
//                                                                                                                    //
//--------------------------------------------------------------------------------------------------------------------//
void  CoMasterDemo::start(void)
{
   //---------------------------------------------------------------------------------------------------
   // Print application information
   //
   fprintf(stdout, "\n\n");
   fprintf(stdout, "###############################################################################\n");
   fprintf(stdout, "# uMIC.200 CANopen Master Demo                                                #\n");
   fprintf(stdout, "###############################################################################\n");
   fprintf(stdout, "\n");
   fprintf(stdout, "Using library: %s\n", ComMgrGetVersionString(eCOM_VERSION_STACK));
   fprintf(stdout, "Configuration: \n%s\n", ComMgrGetConfiguration());
   fprintf(stdout, "Use CTRL-C to quit this demo.\n");
   fprintf(stdout, "\n");



   //---------------------------------------------------------------------------------------------------
   // Initialise the CANopen master stack
   // The bitrate value is a dummy here, since the bitrate is set via the CANpie server configuration 
   // file.
   //
   ComMgrInit(ubCanChannelP, ubNetworkP, eCP_BITRATE_500K, ubMasterNodeIdP, eCOM_MODE_NMT_MASTER);

   //---------------------------------------------------------------------------------------------------
   // The function ComMgrNetTimerEvent() is called every 10 ms inside onTimerEvent(). We tell the 
   // CANopen master stack about this update period here in order to work with correkt timer
   // ticks inside the stack. Please note that the parameter defines the time in micro-seconds.
   //
   ComTmrSetPeriod(TIMER_CYCLE_PERIOD * 1000);

   //---------------------------------------------------------------------------------------------------
   // Initialise an empty device information structre and add it to the master for later calls
   // the the ComNode API
   //
   for (uint8_t ubNodeIdT = 1; ubNodeIdT <= 127; ubNodeIdT++)
   {
      ComNodeSetDefault(&atsComNodeP[ubNodeIdT - 1]);
      ComMgrNodeAdd(ubNetworkP, ubNodeIdT, &atsComNodeP[ubNodeIdT - 1]);
   }

   //---------------------------------------------------------------------------------------------------
   // Configuration of the digital I/O module in the starter-kit:
   // RPDO identifier (1400:01h) - 333h
   // Port direction  (5FF5:00h) - all outputs
   //
   atsConfigDigitalP[0].uwIndex     = 0x1400;
   atsConfigDigitalP[0].ubSubIndex  = 0x01;
   atsConfigDigitalP[0].ulDataSize  = 4;
   atsConfigDigitalP[0].ubMarker    = eOBJECT_MARKER_DIGITAL_CONFIG;
   atsConfigDigitalP[0].pvdData     = &ulConfigIdentifierP;

   atsConfigDigitalP[1].uwIndex     = 0x5FF5;
   atsConfigDigitalP[1].ubSubIndex  = 0x00;
   atsConfigDigitalP[1].ulDataSize  = 1;
   atsConfigDigitalP[1].ubMarker    = eOBJECT_MARKER_DIGITAL_CONFIG;
   atsConfigDigitalP[1].pvdData     = &ulConfigPortDirectionP;

   btDigitalModuleFoundP = false;

   //---------------------------------------------------------------------------------------------------
   // start the CANopen master stack
   //
   ComMgrStart(ubNetworkP);

   clTimerP.start(TIMER_CYCLE_PERIOD);

   //---------------------------------------------------------------------------------------------------
   // start master detection procedure
   //
   ComNmtMasterDetection(ubNetworkP, 0);


   //---------------------------------------------------------------------------------------------------
   // CANopen master is heartbeat producer, use configured time value, 0 is default
   //
   ComNmtSetHbProdTime(ubNetworkP, uwHeartbeatTimeP);
}


//--------------------------------------------------------------------------------------------------------------------//
// CoMasterDemo::stop()                                                                                               //
//                                                                                                                    //
//--------------------------------------------------------------------------------------------------------------------//   
void CoMasterDemo::stop(void)
{
   clTimerP.stop();
   
   ComMgrRelease(ubNetworkP);

   emit finished();
}


//--------------------------------------------------------------------------------------------------------------------//
// setup_signal_handler()                                                                                             //
// setup handler for SIGHUP and SIGTERM                                                                               //
//--------------------------------------------------------------------------------------------------------------------//
static int setup_signal_handler(void)
{

   struct sigaction tsSigHupT, tsSigIntT, tsSigTermT;

   //---------------------------------------------------------------------------------------------------
   // setup handler for HUP
   //
   tsSigHupT.sa_handler = CoMasterDemo::signalHandlerHup;
   sigemptyset(&tsSigHupT.sa_mask);
   tsSigHupT.sa_flags = 0;
   tsSigHupT.sa_flags |= SA_RESTART;

   if (sigaction(SIGHUP, &tsSigHupT, 0))
   {
      return 1;
   }

   //---------------------------------------------------------------------------------------------------
   // setup handler for INT
   //
   tsSigIntT.sa_handler = CoMasterDemo::signalHandlerInt;
   sigemptyset(&tsSigIntT.sa_mask);
   tsSigIntT.sa_flags |= SA_RESTART;

   if (sigaction(SIGINT, &tsSigIntT, 0))
   {
      return 3;
   }

   //---------------------------------------------------------------------------------------------------
   // setup handler for TERM
   //
   tsSigTermT.sa_handler = CoMasterDemo::signalHandlerTerm;
   sigemptyset(&tsSigTermT.sa_mask);
   tsSigTermT.sa_flags |= SA_RESTART;

   if (sigaction(SIGTERM, &tsSigTermT, 0))
   {
      return 3;
   }

   return 0;

}