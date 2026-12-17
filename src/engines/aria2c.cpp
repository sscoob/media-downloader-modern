/*
 *
 *  Copyright (c) 2021
 *  name : Francis Banyikwa
 *  email: mhogomchungu@gmail.com
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include "aria2c.h"
#include "../utility.h"
#include "../settings.h"

#include <mutex>
#include <unordered_map>

namespace
{
struct aria2cFilterState
{
	size_t lastIndex = 0 ;
	QByteArray error ;
} ;

struct aria2cFilterStateTable
{
	std::mutex mutex ;
	std::unordered_map< const aria2c::aria2c_dlFilter *,aria2cFilterState > states ;
} ;

aria2cFilterStateTable& aria2cFilterStates()
{
	static aria2cFilterStateTable table ;
	return table ;
}

aria2cFilterState getAria2cFilterState( const aria2c::aria2c_dlFilter * filter )
{
	auto& t = aria2cFilterStates() ;
	std::lock_guard< std::mutex > lock( t.mutex ) ;
	return t.states[ filter ] ;
}

void setAria2cFilterState( const aria2c::aria2c_dlFilter * filter,const aria2cFilterState& state )
{
	auto& t = aria2cFilterStates() ;
	std::lock_guard< std::mutex > lock( t.mutex ) ;
	t.states[ filter ] = state ;
}

void eraseAria2cFilterState( const aria2c::aria2c_dlFilter * filter )
{
	auto& t = aria2cFilterStates() ;
	std::lock_guard< std::mutex > lock( t.mutex ) ;
	t.states.erase( filter ) ;
}
}

QJsonObject aria2c::controlStructure()
{
	QJsonObject oo ;

	oo.insert( "Connector","&&" ) ;

	oo.insert( "lhs",utility::QJsonObj( "startsWith","[#" ) ) ;

	oo.insert( "rhs",utility::QJsonObj( "contains","CN:" ) ) ;

	return oo ;
}

QJsonObject aria2c::set( QJsonObject obj,const QJsonObject& )
{
	obj.insert( "AutoUpdate",true ) ;

	obj.insert( "Version",1 ) ;

	obj.insert( "ShowListTableBoundary",QJsonObject() ) ;

	obj.insert( "DefaultListCmdOptions",QJsonArray() ) ;

	if( utility::platformIsWindows() ){

		obj.insert( "DownloadUrl","https://api.github.com/repos/motrixapp/aria2/releases/latest" ) ;
	}

	obj.insert( "Name","aria2c" ) ;

	obj.insert( "CookieArgument","" ) ;

	obj.insert( "DefaultDownLoadCmdOptions",QJsonArray() ) ;

	auto line = "                                                                               " ;

	obj.insert( "SkipLineWithText",utility::QJsonArrayJoin( line ) ) ;

	QString name = "aria2c" ;

	utility::addJsonCmd json( obj ) ;

	json.add( "Generic",{ { "x86",name,{ "stdbuf","-o","L",name } },
			      { "amd64",name,{ "stdbuf","-o","L",name } } } ) ;

	auto exe = name + ".exe" ;

	json.add( "Windows",{ { "x86",exe },{ "amd64",exe, } } ) ;

	json.done() ;

	obj.insert( "RemoveText",QJsonArray() ) ;

	obj.insert( "SplitLinesBy",utility::QJsonArrayJoin( "\n","\r" ) ) ;

	obj.insert( "PlayListIdArguments",QJsonArray() ) ;

	obj.insert( "RequiredMinimumVersionOfMediaDownloader","2.2.0" ) ;

	obj.insert( "PlaylistItemsArgument","" ) ;

	obj.insert( "ControlJsonStructure",aria2c::controlStructure() ) ;

	obj.insert( "VersionArgument","--version" ) ;

	obj.insert( "OptionsArgument","" ) ;

	obj.insert( "BackendPath",utility::stringConstants::defaultPath() ) ;

	obj.insert( "VersionStringLine",0 ) ;

	obj.insert( "VersionStringPosition",2 ) ;

	obj.insert( "BatchFileArgument","" ) ;

	obj.insert( "CanDownloadPlaylist",false ) ;

	obj.insert( "LikeYoutubeDl",false ) ;

	obj.insert( "ReplaceOutputWithProgressReport",false ) ;

	return obj ;
}

void aria2c::init( Logger& logger,const engines::enginePaths& enginePath )
{
	auto m = enginePath.enginePath( "aria2c.json" ) ;

	if( QFile::exists( m ) ){

		QFile file( m ) ;

		if( file.open( QIODevice::ReadOnly ) ){

			auto s = QJsonDocument::fromJson( file.readAll() ).object() ;

			file.close() ;

			auto version = s.value( "Version" ).toInt() ;

			if( version < 1 ){

				QFile::remove( m ) ;
			}
		}
	}

	if( !QFile::exists( m ) ){

		QJsonObject obj ;

		obj.insert( "Name","aria2c" ) ;
		obj.insert( "Version",1 ) ;

		engines::file( m,logger ).write( obj ) ;
	}
}

bool aria2c::foundNetworkUrl( const QString& e )
{
	utility::CPU cpu ;

	if( utility::platformIsWindows() ){

		if( cpu.x86_32() ){

			return e.endsWith( "win32-ia32.zip" ) ;
		}else{
			return e.endsWith( "win32-x64.zip" ) ;
		}
	}else{
		return false ;
	}
}

QByteArray& aria2c::trimProgressLine( QByteArray& e )
{
	if( e.endsWith( ']' ) ){

		e.truncate( e.size() - 1 ) ;
	}

	return e ;
}

aria2c::~aria2c()
{
}

aria2c::aria2c( const engines& engines,const engines::engine& engine,QJsonObject& ) :
	engines::engine::baseEngine( engines.Settings(),engine,engines.processEnvironment() ),
	m_engines( engines )
{
}

void aria2c::updateVersionString( QString& e )
{
	e.replace( "-motrix","" ) ;
}

bool aria2c::meetCondition( const engines::engine&,const QByteArray& e )
{
	return e.startsWith( "[DL:" ) || e.startsWith( "[#" ) ;
}

class aria2cFilter : public engines::engine::baseEngine::filterOutPut
{
public:
	aria2cFilter( const engines::engine& engine ) : m_engine( engine )
	{
	}
	engines::engine::baseEngine::filterOutPut::result
	formatOutput( const filterOutPut::args& args ) const override
	{
		auto skipCondition = []( const engines::engine&,const QByteArray& ){

			return false ;
		} ;
		return { args.outPut,m_engine,{ aria2c::meetCondition,skipCondition } } ;
	}
	bool meetCondition( const filterOutPut::args& args ) const override
	{
		return aria2c::meetCondition( m_engine,args.outPut ) ;
	}
	const engines::engine& engine() const override
	{
		return m_engine ;
	}
private:
	const engines::engine& m_engine ;
} ;

engines::engine::baseEngine::FilterOutPut aria2c::filterOutput( int )
{
	const engines::engine& engine = engines::engine::baseEngine::engine() ;

	return { util::types::type_identity< aria2cFilter >(),engine } ;
}

engines::engine::baseEngine::DataFilter aria2c::Filter( int id )
{
	auto& s = engines::engine::baseEngine::Settings() ;
	const auto& engine = engines::engine::baseEngine::engine() ;

	return { util::types::type_identity< aria2c::aria2c_dlFilter >(),s,engine,id } ;
}

QString aria2c::updateTextOnCompleteDownlod( const QString& uiText,
					     const QString& bkText,
					     const QString& dopts,
					     const QString& tabName,
					     const finishedState& f )
{
	if( f.success() ){

		auto m = engines::engine::baseEngine::processCompleteStateText( f ) ;
		auto e = engines::engine::baseEngine::timer::stringElapsedTime( f.duration() ) ;

		return m + ", " + e + "\n" + uiText ;

	}else if( f.cancelled() ){

		return engines::engine::baseEngine::updateTextOnCompleteDownlod( uiText,bkText,dopts,tabName,f ) ;
	}else{
		using functions = engines::engine::baseEngine ;

		if( uiText.contains( "Unrecognized URI or unsupported protocol" ) ){

			return functions::errorString( f,functions::errors::unknownUrl,bkText ) ;

		}else if( uiText.contains( "failed:No address returned" ) ){

			return functions::errorString( f,functions::errors::noNetwork,bkText ) ;
		}else{
			auto m = engines::engine::baseEngine::processCompleteStateText( f ) ;
			return m + "\n" + bkText ;
		}
	}
}

void aria2c::updateDownLoadCmdOptions( const engines::engine::baseEngine::updateOpts& e,
				       bool s,
				       const QStringList& extraOpts )
{
	engines::engine::baseEngine::updateDownLoadCmdOptions( e,s,extraOpts ) ;

	if( !e.ourOptions.contains( "-d" ) ){

		e.ourOptions.append( "-d" ) ;
		e.ourOptions.append( m_engines.Settings().downloadFolder() ) ;
	}
}

aria2c::aria2c_dlFilter::aria2c_dlFilter( settings&,const engines::engine& engine,int id ) :
	engines::engine::baseEngine::filter( engine,id ),
	m_processId( id )
{
	Q_UNUSED( m_processId )
}

const QByteArray& aria2c::aria2c_dlFilter::operator()( Logger::Data& s )
{
	const auto data = s.toStringList() ;

	auto state = getAria2cFilterState( this ) ;

	if( state.lastIndex > data.size() ){

		state.lastIndex = data.size() ;
	}

	struct stateUpdater
	{
		const aria2c_dlFilter * self ;
		aria2cFilterState& state ;
		~stateUpdater()
		{
			setAria2cFilterState( self,state ) ;
		}
	} updater{ this,state } ;

	while( state.lastIndex < data.size() ){

		const auto& e = data[ state.lastIndex ] ;
		state.lastIndex++ ;

		if( e.contains( " Download complete: " ) ){

			m_fileName = e.mid( e.indexOf( " Download complete: " ) + 20 ) ;

			s.addFileName( m_fileName ) ;

		}else if( e.contains( "Unrecognized URI or unsupported protocol" ) ){

			state.error = "Unrecognized URI or unsupported protocol" ;
			m_tmp = state.error ;
			return m_tmp ;

		}else if( e.contains( "failed:No address returned" ) ){

			state.error = "failed:No address returned" ;
			m_tmp = state.error ;
			return m_tmp ;

		}else if( e.contains( "[ERROR]" ) ){

			state.error = e ;
		}
	}

	if( s.lastLineIsProgressLine() ){

		const auto& mm = s.lastText() ;

		auto w = mm.indexOf( ' ' ) ;

		if( w != -1 ){

			for( ; w < mm.size() ; w++ ){

				if( mm[ w ] != ' ' ){

					break ;
				}
			}
		}else{
			w = 0 ;
		}

		m_tmp = mm.mid( w ) ;

		aria2c::trimProgressLine( m_tmp ) ;

		return m_tmp ;
	}

	if( !state.error.isEmpty() ){

		if( m_fileName.isEmpty() || ( s.doneDownloading() && utility::stringConstants::downloadFailed( s.lastText() ) ) ){

			m_tmp = state.error ;
			return m_tmp ;
		}
	}

	if( m_fileName.isEmpty() ){

		return m_preProcessing.text() ;
	}else{
		return m_fileName ;
	}
}

aria2c::aria2c_dlFilter::~aria2c_dlFilter()
{
	eraseAria2cFilterState( this ) ;
}
