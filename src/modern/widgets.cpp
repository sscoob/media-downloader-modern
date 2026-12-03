/*
 *  Media Downloader Modern: presentation layer on top of Media Downloader.
 *  Licensed under GPLv2+, same as the rest of the project.
 */

#include "theme.h"
#include "widgets.h"

#include <QAbstractItemModel>
#include <QStyle>

namespace modern
{
void showTogether( QWidget * source,QWidget * target )
{
	auto sync = [ source,target ](){ target->setVisible( !source->isHidden() ) ; } ;

	new Watch( source,{ QEvent::ShowToParent,QEvent::HideToParent },sync ) ;

	sync() ;
}

void hideWhenDisabled( QPushButton * w )
{
	auto sync = [ w ](){ w->setVisible( w->isEnabled() ) ; } ;

	new Watch( w,{ QEvent::EnabledChange },sync ) ;

	sync() ;
}

QFrame * urlField( QWidget * parent,QLineEdit * url,const QString& placeholder,const QList< QWidget * >& trailing )
{
	auto field = new QFrame( parent ) ;

	field->setProperty( "modern","field" ) ;

	auto m = new QHBoxLayout( field ) ;

	m->setContentsMargins( 14,6,6,6 ) ;
	m->setSpacing( 4 ) ;

	auto link = new QLabel( field ) ;

	link->setPixmap( pixmap( "link",tokens().muted,18 ) ) ;

	url->setProperty( "modern","bare" ) ;
	url->setPlaceholderText( placeholder ) ;
	url->setAccessibleName( placeholder ) ;

	m->addWidget( link ) ;
	m->addWidget( url,1 ) ;

	for( auto it : trailing ){

		m->addWidget( it ) ;
	}

	auto focus = [ field,url ](){

		field->setProperty( "focus",url->hasFocus() ) ;
		field->style()->unpolish( field ) ;
		field->style()->polish( field ) ;
	} ;

	new Watch( url,{ QEvent::FocusIn,QEvent::FocusOut },focus ) ;

	showTogether( url,field ) ;

	return field ;
}

namespace
{
	// Same as the presets in the menu, but these work on every website and take the
	// closest available quality instead of failing.
	const char * best  = "-f bestvideo[ext=mp4][vcodec^=av]+bestaudio[ext=m4a]/bestvideo[ext=mp4]+bestaudio[ext=m4a]/bestvideo+bestaudio/best[ext=mp4]/best" ;
	const char * video = "-f bestvideo[height<=%1][ext=mp4][vcodec^=avc]+bestaudio[ext=m4a]/bestvideo[height<=%1]+bestaudio/best[height<=%1]/best" ;
	const char * mp3   = "-f bestaudio/best --extract-audio --audio-quality 0 --audio-format mp3 --embed-thumbnail" ;

	struct Chip
	{
		QPushButton * button ;
		QString options ;
		QString alias ; // unique part of the matching preset
	} ;

	bool matches( const Chip& e,const QString& text )
	{
		return text == e.options || ( !e.alias.isEmpty() && text.contains( e.alias ) ) ;
	}
}

QWidget * formatBar( QWidget * parent,QLineEdit * options,QComboBox * engine,QPushButton * menu,QWidget * advanced )
{
	auto bar = new QWidget( parent ) ;
	auto m   = new QHBoxLayout( bar ) ;

	m->setContentsMargins( 0,0,0,0 ) ;
	m->setSpacing( 8 ) ;

	QList< Chip > chips ;

	auto add = [ & ]( const QString& text,const QString& tip,const QString& opts,const QString& alias ){

		auto b = new QPushButton( text,bar ) ;

		b->setProperty( "modern","chip" ) ;
		b->setCheckable( true ) ;
		b->setToolTip( tip ) ;
		b->setCursor( Qt::PointingHandCursor ) ;

		m->addWidget( b ) ;

		chips.append( { b,opts,alias } ) ;
	} ;

	add( QObject::tr( "Auto" ),QObject::tr( "Let the app choose" ),QString(),QString() ) ;
	add( QObject::tr( "Best" ),QObject::tr( "Best video and audio" ),best,QString() ) ;
	add( "1080p",QObject::tr( "Full HD video, or the closest there is" ),QString( video ).arg( 1080 ),"format_note*=1080p" ) ;
	add( "720p",QObject::tr( "HD video, smaller file" ),QString( video ).arg( 720 ),"format_note*=720p" ) ;
	add( "MP3",QObject::tr( "Audio only" ),mp3,"--audio-format mp3" ) ;

	auto sync = [ chips,options,engine ](){

		auto text  = options->text().trimmed() ;
		auto ytDlp = engine->currentText().contains( "yt-dlp" ) ;

		for( const auto& it : chips ){

			it.button->setChecked( matches( it,text ) ) ;
			it.button->setVisible( ytDlp || it.options.isEmpty() ) ;
			it.button->setEnabled( options->isEnabled() ) ;
		}
	} ;

	for( const auto& it : chips ){

		QObject::connect( it.button,&QPushButton::clicked,bar,[ it,options,sync ](){

			options->setText( it.options ) ;

			sync() ;
		} ) ;
	}

	QObject::connect( options,&QLineEdit::textChanged,bar,sync ) ;
	QObject::connect( engine,&QComboBox::currentTextChanged,bar,sync ) ;

	new Watch( options,{ QEvent::EnabledChange },sync ) ;

	menu->setProperty( "modern","chip" ) ;
	menu->setProperty( "hasMenu",true ) ;
	menu->setCursor( Qt::PointingHandCursor ) ;

	relabel( menu,"Options",QObject::tr( "More" ) ) ;

	m->addWidget( menu ) ;
	m->addStretch() ;

	auto toggle = new QPushButton( QObject::tr( "Advanced" ),bar ) ;

	setRole( toggle,Role::Ghost,"sliders-horizontal" ) ;

	toggle->setCheckable( true ) ;

	advanced->hide() ;

	QObject::connect( toggle,&QPushButton::toggled,advanced,&QWidget::setVisible ) ;

	// The "hide controls" actions also hide the engine box
	new Watch( engine,{ QEvent::ShowToParent,QEvent::HideToParent },[ bar,engine,advanced,toggle ](){

		bar->setVisible( !engine->isHidden() ) ;

		advanced->setVisible( !engine->isHidden() && toggle->isChecked() ) ;
	} ) ;

	m->addWidget( toggle ) ;

	sync() ;

	return bar ;
}

QWidget * formRow( QWidget * parent,QWidget * label,const QList< QWidget * >& widgets )
{
	auto row = new QWidget( parent ) ;
	auto m   = new QHBoxLayout( row ) ;

	m->setContentsMargins( 0,0,0,0 ) ;
	m->setSpacing( 8 ) ;

	label->setFixedWidth( 130 ) ;

	auto l = qobject_cast< QLabel * >( label ) ;

	if( l ){

		l->setProperty( "modern","caption" ) ;
		l->setAlignment( Qt::AlignLeading | Qt::AlignVCenter ) ;
		l->setWordWrap( true ) ;
	}

	m->addWidget( label ) ;

	for( int i = 0 ; i < widgets.size() ; i++ ){

		m->addWidget( widgets[ i ],i == 0 ? 1 : 0 ) ;
	}

	return row ;
}

namespace
{
	class EmptyState : public QWidget
	{
	public:
		EmptyState( QTableWidget * t,const QString& iconName,const QString& title,const QString& text ) :
			QWidget( t->viewport() ),m_table( t )
		{
			this->setAttribute( Qt::WA_TransparentForMouseEvents ) ;

			auto m = new QVBoxLayout( this ) ;

			m->setSpacing( 6 ) ;
			m->addStretch() ;

			auto image = new QLabel( this ) ;

			image->setPixmap( pixmap( iconName,tokens().muted,40 ) ) ;
			image->setAlignment( Qt::AlignCenter ) ;

			auto a = new QLabel( title,this ) ;

			a->setProperty( "modern","section" ) ;
			a->setAlignment( Qt::AlignCenter ) ;

			auto b = caption( text,this ) ;

			b->setAlignment( Qt::AlignCenter ) ;

			m->addWidget( image ) ;
			m->addSpacing( 6 ) ;
			m->addWidget( a ) ;
			m->addWidget( b ) ;
			m->addStretch() ;

			auto sync = [ this ](){ this->sync() ; } ;

			QObject::connect( t->model(),&QAbstractItemModel::rowsInserted,this,sync ) ;
			QObject::connect( t->model(),&QAbstractItemModel::rowsRemoved,this,sync ) ;
			QObject::connect( t->model(),&QAbstractItemModel::modelReset,this,sync ) ;

			new Watch( t->viewport(),{ QEvent::Resize },sync ) ;

			this->sync() ;
		}
	private:
		void sync()
		{
			this->setGeometry( m_table->viewport()->rect() ) ;
			this->setVisible( m_table->rowCount() == 0 ) ;
		}
		QTableWidget * m_table ;
	} ;
}

void emptyState( QTableWidget * t,const QString& iconName,const QString& title,const QString& text )
{
	new EmptyState( t,iconName,title,text ) ;
}
}
